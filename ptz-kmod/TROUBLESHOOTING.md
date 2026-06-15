# PTZ Troubleshooting: Hardware PWM

이 문서는 `/dev/afterveda_ptz`에 명령을 썼을 때 커널 모듈 상태는 바뀌지만 실제 서보가 움직이지 않는 경우를 다룬다. 특히 Raspberry Pi 하드웨어 PWM 설정 충돌을 확인하는 절차를 정리한다.

## 증상

커널 모듈은 정상적으로 로드되고 장치 파일도 존재한다.

```bash
lsmod | grep afterveda
ls -l /dev/afterveda_ptz
sudo cat /dev/afterveda_ptz
```

명령을 쓰면 상태값도 정상적으로 바뀐다.

```bash
echo "pan=150 tilt=135" | sudo tee /dev/afterveda_ptz
sudo cat /dev/afterveda_ptz
```

```txt
pan=150 tilt=135
```

하지만 실제 서보가 움직이지 않는다. 이 경우 `/dev/afterveda_ptz` write, 명령 파싱, 내부 상태 업데이트는 동작했지만 PWM 하드웨어 적용 경로에 문제가 있을 수 있다.

PWM debugfs에서 요청값은 들어갔지만 실제 하드웨어 상태가 disabled로 보일 수 있다.

```txt
requested configuration: enabled, 1500000/20000000 ns
actual configuration:    disabled, 0/0 ns
```

## 원인 후보

`afterveda_ptz.ko`는 Linux PWM framework를 통해 Raspberry Pi 하드웨어 PWM을 사용한다. 배선, 서보 전원, GND 공통 연결이 정상인데도 커널 모듈에서만 움직이지 않는다면 하드웨어 PWM 설정 충돌을 먼저 확인한다.

특히 `/boot/firmware/config.txt`에 아래 설정들이 같이 있으면 PWM 자원을 중복으로 건드릴 수 있다.

```txt
dtparam=audio=on
dtoverlay=pwm-2chan
dtoverlay=afterveda-ptz
```

`dtparam=audio=on`은 Raspberry Pi 오디오가 PWM 자원과 엮일 수 있다. `pwm-2chan`은 범용 PWM overlay이고, `afterveda-ptz` overlay가 이미 GPIO18/GPIO19 pinctrl과 PWM device 연결을 처리하므로 역할이 겹칠 수 있다.

## 권장 설정

하드웨어 PWM 충돌 가능성을 줄이기 위해 범용 PWM/audio 설정을 끄고 `afterveda-ptz` overlay만 둔다.

```txt
#dtparam=audio=on
#dtoverlay=pwm-2chan
dtoverlay=afterveda-ptz
```

설정 변경 후 재부팅한다.

```bash
sudo reboot
```

## 검증

재부팅 후 모듈을 다시 올리고 장치 파일을 확인한다.

```bash
cd ~/workspace/afterveda-bsp/ptz-kmod
sudo insmod afterveda_ptz.ko
ls -l /dev/afterveda_ptz
sudo cat /dev/afterveda_ptz
```

큰 각도 차이로 움직임을 확인한다.

```bash
echo "pan=30 tilt=20" | sudo tee /dev/afterveda_ptz
sleep 1
echo "pan=150 tilt=135" | sudo tee /dev/afterveda_ptz
```

현재 안전 범위는 Pan `30..150`, Tilt `20..135`다. 범위를 벗어난 값은 커널 모듈 내부에서 clamp된다.

## 체크리스트

- Raspberry Pi GND와 외부 서보 전원 GND가 공통인지 확인한다.
- 서보 전원 용량이 충분한지 확인한다.
- GPIO18/GPIO19가 다른 overlay나 서비스에서 사용 중인지 확인한다.
- `/boot/firmware/config.txt`에 `dtparam=audio=on` 또는 `dtoverlay=pwm-2chan`이 같이 켜져 있지 않은지 확인한다.
- `gpiozero` 같은 사용자 공간 테스트는 되는데 커널 모듈만 안 되면 하드웨어 PWM 설정 충돌을 우선 확인한다.
