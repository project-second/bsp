# Afterveda PTZ Kernel Module Design

이 문서는 `afterveda_ptz.ko`의 내부 구조를 설명한다. 이 모듈의 책임은 사용자 공간에서 받은 절대 Pan/Tilt 각도를 안전 범위로 clamp하고, Linux PWM framework를 통해 Raspberry Pi 하드웨어 PWM에 적용하는 것이다.

ONVIF 좌표계, 속도, 홈 포지션, 정지 정책은 커널 모듈의 책임이 아니다. `afterveda-onvif` 같은 애플리케이션 레이어가 ONVIF PTZ 요청을 실제 `pan=<deg> tilt=<deg>` 명령으로 변환한다.

## 전체 구조

```txt
ONVIF client
-> afterveda-onvif
-> /dev/afterveda_ptz
-> afterveda_ptz.ko
-> Linux PWM framework
-> Raspberry Pi hardware PWM
-> GPIO18/GPIO19
-> Pan/Tilt servo
```

## 핀 매핑

현재 핀 매핑은 BCM GPIO 번호 기준이다.

| 역할 | BCM GPIO | 물리 핀 | PWM |
|---|---:|---:|---|
| Pan, 좌우 | GPIO18 | 12 | PWM channel 0 |
| Tilt, 상하 | GPIO19 | 35 | PWM channel 1 |

## Device Tree Overlay

`overlays/afterveda-ptz-overlay.dts`는 GPIO18/GPIO19를 PWM alternate function으로 설정하고, 루트 아래에 platform device를 만든다.

```dts
brcm,pins = <18 19>;
brcm,function = <2 2>;
```

```dts
compatible = "afterveda,ptz-pwm";
pwms = <&pwm 0 20000000 0>, <&pwm 1 20000000 0>;
pwm-names = "pan", "tilt";
```

`20000000`은 PWM period 20 ms다. 일반 RC 서보는 보통 20 ms 주기에서 0.5 ms..2.5 ms 정도의 high pulse 폭으로 각도를 결정한다.

## Driver Probe Flow

`afterveda_ptz_driver.c`는 platform driver다. Device Tree의 compatible 문자열이 `"afterveda,ptz-pwm"`인 노드와 매칭된다.

probe 순서:

1. `struct afterveda_ptz` 상태 구조체를 할당한다.
2. `mutex`와 기본 Pan/Tilt 위치를 초기화한다.
3. `devm_pwm_get()`으로 `pan`, `tilt` PWM을 가져온다.
4. 기본 위치 `90/90`을 PWM으로 적용한다.
5. `/dev/afterveda_ptz` 문자 장치를 생성한다.

remove 시에는 문자 장치를 제거하고 Pan/Tilt PWM을 disable한다.

## Character Device

`afterveda_ptz_chardev.c`는 사용자 공간 인터페이스를 담당한다.

장치 파일:

```txt
/dev/afterveda_ptz
```

읽기 응답:

```txt
pan=90 tilt=90
```

쓰기 입력:

```txt
pan=<deg> tilt=<deg>
```

쓰기 동작은 사용자 명령을 최대 63자까지 복사하고, `strim()`으로 앞뒤 공백을 제거한 뒤 `afterveda_ptz_run_command_locked()`로 넘긴다. 명령 처리 중에는 `ptz->lock` mutex로 상태 변경을 보호한다.

## Command Parser

`afterveda_ptz_cmd.c`는 `/dev/afterveda_ptz`에 들어온 텍스트 명령을 해석한다.

지원 명령:

| 명령 | 의미 |
|---|---|
| `pan=<deg> tilt=<deg>` | 지정한 절대 각도로 이동 |

`pan`과 `tilt` 중 하나라도 없거나 정수 파싱에 실패하면 `-EINVAL`을 반환한다.

내부 각도는 degree가 아니라 millidegree 단위로 저장한다.

```c
#define AFTERVEDA_PTZ_MDEG_PER_DEG 1000
```

예를 들어 90도는 내부적으로 `90000`으로 저장된다.

각도 범위:

| 축 | 범위 |
|---|---:|
| Pan | 30..150 degrees |
| Tilt | 20..135 degrees |

범위를 벗어나는 값은 최소/최대 각도로 clamp된다.

## PWM Conversion

`afterveda_ptz_pwm.c`는 각도를 PWM pulse width로 변환한다.

현재 설정값:

```c
#define AFTERVEDA_PTZ_PERIOD_NS 20000000
#define AFTERVEDA_PTZ_PULSE_MIN_NS 500000
#define AFTERVEDA_PTZ_PULSE_MAX_NS 2500000
```

PWM 주기는 20 ms이고, duty pulse는 0.5 ms..2.5 ms 사이에서 선형으로 계산된다.

```txt
0 deg   -> 0.5 ms
90 deg  -> 1.5 ms
180 deg -> 2.5 ms
```

적용은 GPIO bit-banging이 아니라 Linux PWM framework API로 한다.

```c
pwm_init_state(pwm, &state);
state.period = AFTERVEDA_PTZ_PERIOD_NS;
state.duty_cycle = afterveda_ptz_angle_to_duty_ns(angle);
state.enabled = true;
pwm_apply_might_sleep(pwm, &state);
```

## Concurrency

사용자 read/write가 같은 `pan_mdeg`, `tilt_mdeg` 값을 만진다. 상태 접근은 `ptz->lock` mutex로 보호한다.

```txt
read/write path -> mutex_lock(&ptz->lock)
```

별도 background worker나 연속 이동 상태는 없다. 연속 이동은 애플리케이션 레이어가 주기적으로 새 절대 위치를 써서 구현한다.

## Layer Boundary

BSP 커널 모듈은 하드웨어 인터페이스만 제공한다.

```txt
text command -> angle clamp -> PWM conversion -> Linux PWM framework
```

ONVIF 애플리케이션은 다음 정책을 처리한다.

- ONVIF 좌표를 실제 Pan/Tilt 각도로 변환
- `ContinuousMove`의 주기적 위치 업데이트
- `RelativeMove`의 delta 계산
- `Stop`의 타이머 중단
- `GotoHomePosition`의 home 각도 선택

이 경계를 유지하면 커널 모듈은 단순한 하드웨어 레이어로 남고, 제품 정책은 사용자 공간에서 바꿀 수 있다.
