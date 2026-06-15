# Afterveda PTZ Kernel Module

Raspberry Pi GPIO18/GPIO19 하드웨어 PWM으로 Pan/Tilt 서보를 제어하는 커널 모듈이다. 모듈이 로드되면 `/dev/afterveda_ptz` 문자 장치가 생기고, 사용자 공간은 이 장치에 절대 각도 명령을 기록한다.

```txt
ONVIF client
-> afterveda-onvif
-> /dev/afterveda_ptz
-> afterveda_ptz.ko
-> Linux PWM framework
-> GPIO18/GPIO19
-> Pan/Tilt servo
```

이 모듈은 ONVIF의 `ContinuousMove`, `RelativeMove`, `Stop`, `GotoHomePosition`을 직접 구현하지 않는다. 그런 추상 PTZ 명령은 `afterveda-onvif`에서 실제 각도로 변환하고, 커널 모듈은 `pan=<deg> tilt=<deg>`만 처리한다.

## 하드웨어

| 항목 | 값 |
|---|---|
| 대상 보드 | Raspberry Pi 4/5 64-bit |
| Pan 신호선 | BCM GPIO18, physical pin 12, PWM channel 0 |
| Tilt 신호선 | BCM GPIO19, physical pin 35, PWM channel 1 |
| 서보 전원 | 외부 5V 전원 권장 |
| GND | Raspberry Pi GND와 외부 전원 GND 공통 연결 |

서보 전원은 Raspberry Pi 5V 핀에 직접 의존하지 않는 구성을 권장한다. 테스트 중에는 외부 5V 서보 전원을 즉시 차단할 수 있게 둔다.

## 빌드

커널 모듈은 실행 대상 Pi의 커널 버전과 맞아야 한다. 기본 경로는 Raspberry Pi에서 현재 커널 headers를 사용해 직접 빌드하는 방식이다.

```bash
sudo apt update
sudo apt install -y raspberrypi-kernel-headers build-essential device-tree-compiler
```

커널 headers 확인:

```bash
uname -r
ls -l /lib/modules/$(uname -r)/build
```

빌드:

```bash
cd ~/workspace/afterveda-bsp/ptz-kmod
make
```

빌드 결과:

```txt
afterveda_ptz.ko
afterveda-ptz.dtbo
```

정리:

```bash
make clean
```

크로스 빌드는 기본 경로가 아니다. 꼭 필요하면 대상 Pi와 동일한 커널 소스/headers, kernel host tool, device tree compiler 구성을 맞춘 뒤 진행한다.

## 설치

Bookworm 기준 Raspberry Pi overlay 디렉터리는 보통 `/boot/firmware/overlays/`다.

```bash
sudo cp afterveda-ptz.dtbo /boot/firmware/overlays/
```

`/boot/firmware/config.txt`에 overlay를 추가한다.

```txt
dtoverlay=afterveda-ptz
```

하드웨어 PWM 충돌을 줄이기 위해 범용 PWM/audio 설정은 같이 켜지 않도록 한다.

```txt
#dtparam=audio=on
#dtoverlay=pwm-2chan
dtoverlay=afterveda-ptz
```

설정 변경 후 재부팅한다.

```bash
sudo reboot
```

## 로드

재부팅 후 모듈을 로드한다.

```bash
cd ~/workspace/afterveda-bsp/ptz-kmod
sudo insmod afterveda_ptz.ko
ls -l /dev/afterveda_ptz
dmesg | tail
```

정상 로드되면 `/dev/afterveda_ptz`가 생성되고, `dmesg`에 초기 Pan/Tilt 위치가 출력된다.

모듈을 내릴 때:

```bash
sudo rmmod afterveda_ptz
```

코드나 상수를 수정한 뒤 다시 테스트할 때는 `make`, `rmmod`, `insmod` 순서로 반복한다.

## 명령 테스트

지원 명령은 하나다.

| 명령 | 동작 |
|---|---|
| `pan=<deg> tilt=<deg>` | Pan/Tilt를 지정한 절대 각도로 이동 |

`pan`과 `tilt`를 모두 지정해야 한다.

```bash
echo "pan=120 tilt=80" | sudo tee /dev/afterveda_ptz
echo "pan=150 tilt=135" | sudo tee /dev/afterveda_ptz
```

현재 위치 조회:

```bash
cat /dev/afterveda_ptz
```

응답 형식:

```txt
pan=90 tilt=90
```

범위를 벗어나는 값은 커널 모듈 내부에서 최소/최대 각도로 clamp된다.

## 기본값

| 항목 | 값 |
|---|---:|
| 장치 노드 | `/dev/afterveda_ptz` |
| Device Tree compatible | `afterveda,ptz-pwm` |
| Pan 기본값 | `90` degrees |
| Tilt 기본값 | `90` degrees |
| Pan 범위 | `30..150` degrees |
| Tilt 범위 | `20..135` degrees |
| PWM 주기 | `20 ms` |
| 펄스 폭 | `500 us..2500 us` |

## ONVIF 연동

`afterveda-onvif` 실행 시 PTZ 장치 경로를 지정한다.

```bash
afterveda-onvif \
  --xaddr-host <pi-ip> \
  --rtsp-uri rtsp://<pi-ip>:8554/live \
  --ptz-device /dev/afterveda_ptz
```

ONVIF 애플리케이션은 `ContinuousMove`, `RelativeMove`, `Stop`, `GotoHomePosition` 같은 요청을 실제 각도로 변환한 뒤 `/dev/afterveda_ptz`에 `pan=<deg> tilt=<deg>`를 기록해야 한다.

하드웨어 없이 ONVIF PTZ 흐름만 확인할 때는 ONVIF 서버의 dry-run 옵션을 사용한다. 이 경우 `/dev/afterveda_ptz`에는 쓰지 않고 로그만 출력한다.

## 테스트 순서

1. 서보를 장착하지 않은 상태에서 overlay와 모듈 로드를 먼저 확인한다.
2. `/dev/afterveda_ptz`가 생성됐는지 확인한다.
3. Pan/Tilt 서보를 연결하고 `pan=90 tilt=90`으로 중앙 위치를 확인한다.
4. `pan=120 tilt=80`, `pan=150 tilt=135`처럼 범위 내 여러 절대 위치를 확인한다.
5. 카메라를 장착하기 전에 물리 끝에 닿지 않는지 확인한다.
6. 카메라 장착 후 ONVIF 클라이언트에서 PTZ 버튼 동작을 확인한다.

문제가 생기면 [`TROUBLESHOOTING.md`](TROUBLESHOOTING.md)를 먼저 확인한다. 내부 구조는 [`DESIGN.md`](DESIGN.md)에 정리되어 있다.
