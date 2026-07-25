# Afterveda BSP

Afterveda BSP는 Raspberry Pi의 PTZ 하드웨어를 제어하는 구성요소를 담는다. 현재는 GPIO18/GPIO19의 **하드웨어 PWM**으로 Pan/Tilt 서보를 제어하는 `afterveda_ptz` 커널 모듈을 제공한다.

RTSP와 ONVIF 서버는 별도 애플리케이션의 책임이다. 이 저장소는 애플리케이션이 사용할 `/dev/afterveda_ptz` 장치와 PWM 하드웨어 연결만 담당한다.

## 지원 환경

이 문서는 다음 검증 환경을 기준으로 한다.

| 항목 | 값 |
|---|---|
| 보드 | Raspberry Pi 4 Model B, 64-bit |
| OS | Debian 13 (Trixie) with Raspberry Pi kernel |
| 커널 예시 | `6.18.33+rpt-rpi-v8` |
| PWM 출력 | GPIO18 (Pan/PWM0), GPIO19 (Tilt/PWM1) |

overlay에는 Raspberry Pi 5도 대상에 포함되어 있지만, 이 문서의 하드웨어 검증 절차는 Pi 4에서 확인했다. Pi 5에 배포하기 전에는 [하드웨어 PWM 검증](#하드웨어-pwm-검증)을 반드시 수행한다.

## 구성

| 경로 | 설명 |
|---|---|
| `ptz-kmod/` | `afterveda_ptz.ko` 커널 모듈 소스와 장치 API 참고 문서 |
| `ptz-kmod/overlays/` | GPIO18/GPIO19와 PWM controller를 연결하는 Device Tree overlay 소스 |
| `/dev/afterveda_ptz` | 모듈이 만드는 Pan/Tilt 제어 문자 장치 |

## 하드웨어 연결

| 역할 | BCM GPIO | 물리 핀 | PWM 채널 |
|---|---:|---:|---:|
| Pan 신호 | GPIO18 | 12 | PWM0 |
| Tilt 신호 | GPIO19 | 35 | PWM1 |
| GND | Raspberry Pi GND | 임의 GND 핀 | 외부 전원 GND와 공통 |

- 서보 전원은 충분한 용량의 **외부 5V 전원**을 사용한다. Raspberry Pi 5V 핀만으로 서보를 구동하지 않는다.
- Raspberry Pi GND와 외부 전원 GND를 반드시 공통으로 연결한다.
- 서보의 신호 입력이 Raspberry Pi의 3.3V GPIO 신호를 허용하는지 데이터시트로 확인한다.
- 처음에는 카메라를 장착하지 말고, 외부 전원을 즉시 차단할 수 있는 상태에서 움직임 범위를 확인한다.

## 하드웨어 PWM 설정

이 모듈은 GPIO bit-banging이 아니라 Linux PWM framework를 통해 Raspberry Pi 하드웨어 PWM을 사용한다. `afterveda-ptz.dtbo`는 다음을 한 번에 설정한다.

- GPIO18/19를 PWM alternate function(ALT5)으로 전환한다.
- PWM controller를 활성화한다.
- PWM0을 Pan, PWM1을 Tilt로 `afterveda-ptz` platform device에 연결한다.

따라서 `pwm-2chan`을 추가로 켜면 안 된다. `afterveda-ptz`가 같은 핀과 PWM controller를 이미 설정하므로 중복 overlay가 충돌 원인이 될 수 있다. GPIO18/19를 쓰는 I2S와 Raspberry Pi의 아날로그 PWM audio도 함께 사용하지 않는다.

`/boot/firmware/config.txt`에는 다음처럼 `afterveda-ptz`만 추가한다.

```txt
# GPIO18/19와 PWM 채널을 공유하므로 활성화하지 않는다.
#dtparam=audio=on
#dtparam=i2s=on
#dtoverlay=pwm-2chan

dtoverlay=afterveda-ptz
```

부팅 시 적용된 overlay는 Device Tree에 합쳐져 있으므로 `dtoverlay -l`에 표시되지 않을 수 있다. 이는 오류가 아니다.

## 1. 빌드 준비

다음 예시는 저장소 위치를 고정하지 않는다. 먼저 현재 저장소 경로를 지정한다.

```bash
export REPO_DIR=/path/to/afterveda-bsp
cd "$REPO_DIR/ptz-kmod"
```

실행 중인 커널과 **정확히 같은 버전**의 headers가 필요하다.

```bash
uname -r
test -d "/lib/modules/$(uname -r)/build"

sudo apt update
sudo apt install -y build-essential device-tree-compiler "linux-headers-$(uname -r)"
```

마지막 설치 명령에서 현재 커널 headers를 찾지 못하면, 커널과 패키지 저장소 상태가 맞지 않는 것이다. 커널을 업데이트한 뒤 재부팅하여 headers와 `uname -r`을 일치시킨 후 다시 빌드한다. 다른 커널 버전의 headers로 모듈을 빌드하면 안 된다.

## 2. 모듈과 overlay 빌드

```bash
cd "$REPO_DIR/ptz-kmod"
make
```

성공하면 다음 파일이 생성된다.

```txt
afterveda_ptz.ko
afterveda-ptz.dtbo
```

빌드 산출물 정리:

```bash
make clean
```

## 3. overlay 설치와 재부팅

빌드한 overlay를 부팅 overlay 디렉터리에 설치한다.

```bash
cd "$REPO_DIR/ptz-kmod"
sudo install -m 644 afterveda-ptz.dtbo /boot/firmware/overlays/afterveda-ptz.dtbo
sudoedit /boot/firmware/config.txt
```

위의 [하드웨어 PWM 설정](#하드웨어-pwm-설정) 블록과 같이 `dtoverlay=afterveda-ptz` 한 줄을 추가한 뒤 재부팅한다.

```bash
sudo reboot
```

## 4. 임시 로드와 기본 확인

재부팅 후 모듈을 수동으로 로드한다. 이 단계는 영구 설치 전에 하드웨어를 안전하게 확인하기 위한 것이다.

```bash
cd "$REPO_DIR/ptz-kmod"
sudo insmod ./afterveda_ptz.ko

ls -l /dev/afterveda_ptz
cat /sys/module/afterveda_ptz/version
sudo dmesg | tail -n 30
```

정상이라면 `/dev/afterveda_ptz`가 생성되고 모듈 버전 `1.1.0`이 표시된다. 소스 또는 모듈을 다시 빌드한 경우에는 기존 모듈을 반드시 내린 뒤 다시 올린다.

```bash
sudo rmmod afterveda_ptz
sudo insmod ./afterveda_ptz.ko
```

## 5. PTZ 장치 사용

장치 API의 전체 설명은 [`ptz-kmod/README.md`](ptz-kmod/README.md)에 있다.

| 항목 | 값 |
|---|---|
| Pan 범위 | `30..150°` |
| Tilt 범위 | `0..160°` |
| 기본/Home 위치 | `pan=90 tilt=45` |
| 연속 이동 속도 | 축별 `-120..120°/s` |
| PWM 주기 | `20 ms` |
| 펄스 폭 | `500..2500 us` |

범위를 벗어난 위치와 속도는 모듈에서 clamp한다. `stop`은 PWM 출력을 끄지 않고, 연속 이동 worker를 멈춘 뒤 마지막 위치의 PWM 신호를 유지한다.

```bash
# 현재 상태 확인
cat /dev/afterveda_ptz

# 절대 위치 이동
echo "pan=120 tilt=80" | sudo tee /dev/afterveda_ptz

# 연속 이동 시작 후 정지
echo "pan_speed=10 tilt_speed=-5" | sudo tee /dev/afterveda_ptz
sleep 1
echo "pan_speed=0 tilt_speed=0" | sudo tee /dev/afterveda_ptz

# 호환 정지 명령
echo "stop" | sudo tee /dev/afterveda_ptz
```

처음에는 기본 위치 근처의 작은 이동으로 신호와 방향을 확인한다. Pan `30/150°`, Tilt `0/160°` 끝값은 기구 간섭이 없는 것을 확인한 뒤에만 시험한다.

## 6. 하드웨어 PWM 검증

먼저 overlay가 만든 platform device와 모듈 드라이버의 결합을 확인한다.

```bash
test -e /sys/bus/platform/devices/afterveda-ptz && echo "platform device: OK"
test -e /sys/bus/platform/drivers/afterveda_ptz/afterveda-ptz && echo "driver binding: OK"
ls -l /dev/afterveda_ptz
```

GPIO18과 GPIO19가 PWM 기능으로 전환되었는지 확인한다. 출력 표기는 도구 버전에 따라 달라질 수 있지만 각각 PWM0과 PWM1 alternate function이어야 한다.

```bash
sudo pinctrl get 18
sudo pinctrl get 19
```

PWM debugfs는 요청값 확인에만 사용한다.

```bash
sudo cat /sys/kernel/debug/pwm
```

`requested configuration`에 `enabled`와 `.../20000000 ns`가 보이면 모듈이 20 ms PWM을 요청한 것이다. 반면 `pwm-bcm2835` 드라이버는 현재 하드웨어 상태 readback을 제공하지 않으므로 `actual configuration: disabled, 0/0 ns`만으로 출력 실패라고 판단하면 안 된다.

최종 확인은 다음 중 하나로 한다.

1. 카메라를 장착하지 않은 서보가 명령에 따라 안전하게 움직이는지 확인한다.
2. 로직 애널라이저 또는 오실로스코프로 GPIO18/19에서 약 20 ms 주기의 PWM 펄스를 확인한다.

서보가 움직이지 않으면 [`ptz-kmod/TROUBLESHOOTING.md`](ptz-kmod/TROUBLESHOOTING.md)의 순서대로 배선, pinctrl, overlay, driver binding을 확인한다.

## 7. 부팅 시 자동 로드

하드웨어 검증이 끝난 뒤에는 현재 커널의 모듈 디렉터리에 설치해 `modprobe`로 자동 로드할 수 있다.

```bash
cd "$REPO_DIR/ptz-kmod"
sudo install -D -m 644 afterveda_ptz.ko "/lib/modules/$(uname -r)/extra/afterveda_ptz.ko"
sudo depmod -a "$(uname -r)"
printf '%s\n' afterveda_ptz | sudo tee /etc/modules-load.d/afterveda-ptz.conf
sudo modprobe afterveda_ptz
```

커널을 업데이트하면 모듈을 다시 빌드하고 이 설치 절차를 반복한다.

ONVIF 서버를 일반 사용자로 실행하려면 장치 권한도 설정한다.

```bash
echo 'KERNEL=="afterveda_ptz", GROUP="video", MODE="0660"' | sudo tee /etc/udev/rules.d/99-afterveda-ptz.rules
sudo udevadm control --reload-rules
sudo usermod -aG video "$USER"
```

로그아웃 후 다시 로그인하거나 재부팅한 뒤 적용된다.

## ONVIF 연동

`afterveda-onvif`는 ONVIF PTZ 요청을 장치 API로 변환한다. 예를 들어 `ContinuousMove`는 `pan_speed`/`tilt_speed`, `AbsoluteMove`는 `pan`/`tilt`, `Stop`은 `pan_speed=0 tilt_speed=0` 또는 `stop`으로 기록한다.

```bash
afterveda-onvif \
  --rtsp-uri rtsp://<pi-ip>:8554/live \
  --ptz-device /dev/afterveda_ptz
```

ONVIF 동작만 확인할 때는 애플리케이션의 dry-run 옵션을 사용한다. BSP 모듈은 ONVIF 정책이나 좌표 변환을 처리하지 않는다.
