# Afterveda PTZ Kernel Module

`afterveda_ptz.ko`는 Raspberry Pi GPIO18/GPIO19 하드웨어 PWM으로 Pan/Tilt 서보를 제어하고, 사용자 공간에 `/dev/afterveda_ptz` 문자 장치를 제공한다.

설치, Device Tree overlay, 부팅 자동 로드, 배선, 하드웨어 PWM 검증은 [상위 README](../README.md)를 기준으로 한다. 이 문서는 장치 API와 모듈 동작을 설명한다.

```txt
ONVIF client
-> afterveda-onvif
-> /dev/afterveda_ptz
-> afterveda_ptz.ko
-> Linux PWM framework
-> GPIO18/PWM0, GPIO19/PWM1
-> Pan/Tilt servo
```

## 장치 API

모듈을 로드하면 `/dev/afterveda_ptz`가 생성된다.

| 명령 | 동작 |
|---|---|
| `pan=<deg> tilt=<deg>` | 두 축을 지정한 절대 각도로 이동 |
| `pan_speed=<deg/s> tilt_speed=<deg/s>` | 두 축의 연속 이동 속도 설정 |
| `pan_speed=0 tilt_speed=0` | 연속 이동 정지 |
| `stop` 또는 `STOP` | 연속 이동 정지 호환 명령 |

위치 명령은 `pan`과 `tilt`를 모두, 속도 명령은 `pan_speed`와 `tilt_speed`를 모두 포함해야 한다. 누락·빈 명령·잘못된 정수는 `EINVAL`으로 거부한다.

```bash
# 상태 읽기
cat /dev/afterveda_ptz

# 절대 이동
echo "pan=120 tilt=80" | sudo tee /dev/afterveda_ptz

# 1초 동안 연속 이동
echo "pan_speed=10 tilt_speed=-5" | sudo tee /dev/afterveda_ptz
sleep 1
echo "pan_speed=0 tilt_speed=0" | sudo tee /dev/afterveda_ptz
```

읽기 응답 형식:

```txt
pan=90 tilt=45 pan_speed=0 tilt_speed=0
```

## 동작 범위와 PWM

| 항목 | 값 |
|---|---:|
| 장치 노드 | `/dev/afterveda_ptz` |
| Device Tree compatible | `afterveda,ptz-pwm` |
| Pan 기본값 | `90°` |
| Tilt 기본값 | `45°` |
| Pan 범위 | `30..150°` |
| Tilt 범위 | `0..160°` |
| 축별 최대 속도 | `120°/s` |
| PWM 주기 | `20 ms` |
| 펄스 폭 | `500..2500 us` |
| 연속 이동 tick | `100 ms` |

위치·속도 모두 모듈 내부에서 범위로 clamp한다. 연속 이동은 100 ms 주기로 위치를 갱신하며, 각 축이 범위 끝에 도달하면 그 축의 속도를 0으로 만든다.

`stop`은 PWM 출력을 비활성화하지 않는다. 위치형 서보가 마지막 각도를 유지하도록 연속 이동 worker만 멈춘다. 모듈을 제거할 때에는 두 PWM 출력을 비활성화한다.

## ONVIF 매핑

| ONVIF 요청 | `/dev/afterveda_ptz` 명령 |
|---|---|
| `ContinuousMove` | `pan_speed=<deg/s> tilt_speed=<deg/s>` |
| `Stop` | `pan_speed=0 tilt_speed=0` 권장, `stop` 호환 |
| `AbsoluteMove` | `pan=<deg> tilt=<deg>` |
| `RelativeMove` | 현재 위치에 delta를 더해 절대 위치 명령으로 변환 |

ONVIF 좌표계, 속도 스케일링, Home 위치 정책은 `afterveda-onvif` 애플리케이션의 책임이다. 이 모듈은 위치·속도·정지 primitive만 제공한다.

## 모듈 버전 확인과 재로드

새 `.ko` 파일을 빌드해도 메모리에 이미 로드된 모듈은 바뀌지 않는다.

```bash
cd /path/to/afterveda-bsp/ptz-kmod
make
sudo rmmod afterveda_ptz
sudo insmod ./afterveda_ptz.ko

modinfo -F version ./afterveda_ptz.ko
cat /sys/module/afterveda_ptz/version
```

두 버전이 모두 `1.1.0`이어야 한다. 문제 해결은 [`TROUBLESHOOTING.md`](TROUBLESHOOTING.md), 내부 구조는 [`DESIGN.md`](DESIGN.md)를 참고한다.
