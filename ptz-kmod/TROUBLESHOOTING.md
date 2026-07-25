# PTZ Troubleshooting: Hardware PWM

이 문서는 `/dev/afterveda_ptz`의 상태값은 바뀌지만 서보가 움직이지 않을 때의 진단 순서를 다룬다. 아래 순서대로 확인하면 overlay, 드라이버 결합, GPIO pin mux, 실제 신호를 구분할 수 있다.

## 1. overlay 설정 확인

`afterveda-ptz`는 GPIO18/19와 PWM controller를 설정하는 유일한 overlay여야 한다.

```bash
grep -nE '^(dtparam=(audio|i2s)=on|dtoverlay=(pwm-2chan|afterveda-ptz))' /boot/firmware/config.txt
test -f /boot/firmware/overlays/afterveda-ptz.dtbo && echo "overlay file: OK"
```

권장 설정은 다음과 같다.

```txt
#dtparam=audio=on
#dtparam=i2s=on
#dtoverlay=pwm-2chan
dtoverlay=afterveda-ptz
```

- GPIO18/19를 쓰는 I2S, Raspberry Pi 아날로그 PWM audio, `pwm-2chan`은 이 구성과 충돌할 수 있다.
- 설정을 바꿨다면 반드시 재부팅한다.
- 부팅 시 적용한 overlay는 `dtoverlay -l`에 보이지 않을 수 있다. 이는 정상이다.

## 2. platform device와 모듈 결합 확인

overlay가 적용되면 `afterveda-ptz` platform device가 생성된다. 모듈을 로드하면 그 장치에 드라이버가 결합된다.

```bash
test -e /sys/bus/platform/devices/afterveda-ptz && echo "platform device: OK"

lsmod | grep afterveda_ptz
test -e /sys/bus/platform/drivers/afterveda_ptz/afterveda-ptz && echo "driver binding: OK"

ls -l /dev/afterveda_ptz
sudo dmesg | grep -i afterveda
```

`platform device`가 없으면 overlay 설치·config 등록·재부팅을 다시 확인한다. device가 있지만 `driver binding` 또는 `/dev/afterveda_ptz`가 없으면 현재 커널에 맞게 모듈을 다시 빌드한 뒤 `insmod`한다.

## 3. GPIO pin mux 확인

GPIO18은 PWM0, GPIO19는 PWM1 alternate function이어야 한다.

```bash
sudo pinctrl get 18
sudo pinctrl get 19
```

도구 버전에 따라 출력 문구는 다르지만 GPIO18은 PWM0, GPIO19는 PWM1 기능으로 보여야 한다. GPIO 또는 다른 기능으로 보이면 다른 overlay가 핀을 점유했거나 `afterveda-ptz`가 적용되지 않은 것이다.

## 4. PWM debugfs를 올바르게 해석하기

다음 명령은 모듈이 PWM framework에 요청한 설정을 보여 준다.

```bash
sudo cat /sys/kernel/debug/pwm
```

예시:

```txt
requested configuration: enabled, 1500000/20000000 ns
actual configuration:    disabled, 0/0 ns
```

첫 줄은 20 ms 주기와 1.5 ms duty pulse를 요청했다는 뜻이다. 두 번째 줄의 `actual disabled`는 단독 실패 근거가 아니다. `pwm-bcm2835` 드라이버는 현재 하드웨어 상태를 readback하는 기능을 제공하지 않아 실제 출력 여부와 무관하게 이 값이 표시될 수 있다.

따라서 `actual disabled`만 보고 overlay나 드라이버를 다시 설정하지 않는다. 이 문서의 platform device, driver binding, pin mux 확인과 다음 실제 신호 확인을 함께 사용한다.

## 5. 실제 PWM과 서보 확인

카메라를 장착하지 않은 상태에서 기본 위치 주변의 작은 이동부터 시험한다.

```bash
echo "pan=100 tilt=55" | sudo tee /dev/afterveda_ptz
sleep 1
echo "pan=90 tilt=45" | sudo tee /dev/afterveda_ptz
```

서보가 움직이지 않으면 다음을 순서대로 확인한다.

1. 로직 애널라이저 또는 오실로스코프로 GPIO18/19에서 약 20 ms 주기의 펄스가 나오는지 확인한다.
2. 외부 5V 서보 전원의 전류 용량이 충분한지 확인한다.
3. Raspberry Pi GND와 외부 전원 GND가 공통인지 확인한다.
4. 서보 신호 입력이 3.3V logic을 허용하는지 확인한다.
5. Pan `30..150°`, Tilt `0..160°` 범위가 실제 기구에 간섭하지 않는지 확인한다.

PWM 신호가 있는데 서보가 움직이지 않으면 배선, 전원, 서보 규격 문제일 가능성이 높다. PWM 신호가 없으면 1~3단계의 overlay, driver binding, pin mux부터 다시 확인한다.

## 6. ONVIF Stop 또는 구버전 모듈 문제

ONVIF 클라이언트에서 이동 후 Stop이 실패하면 장치 API를 직접 확인한다.

```bash
echo "pan_speed=0 tilt_speed=0" | sudo tee /dev/afterveda_ptz
echo "stop" | sudo tee /dev/afterveda_ptz
```

`Invalid argument`가 발생하면 오래된 모듈이 로드됐을 수 있다.

```bash
cd /path/to/afterveda-bsp/ptz-kmod
modinfo -F version ./afterveda_ptz.ko
cat /sys/module/afterveda_ptz/version

sudo rmmod afterveda_ptz
sudo insmod ./afterveda_ptz.ko
cat /sys/module/afterveda_ptz/version
```

빌드 파일과 로드된 모듈 모두 버전 `1.1.0`인지 확인한다.
