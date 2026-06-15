# Afterveda BSP

Afterveda BSP는 Raspberry Pi에서 하드웨어에 직접 닿는 코드를 모아 둔 영역이다. 현재 포함된 주요 구성은 GPIO18/GPIO19 하드웨어 PWM으로 Pan/Tilt 서보를 제어하는 PTZ 커널 모듈이다.

RTSP 송출과 ONVIF 서버 같은 애플리케이션 프로세스는 별도 `afterveda/` 레포 또는 형제 디렉터리에서 관리한다. BSP는 애플리케이션 정책을 해석하지 않고, 하드웨어 인터페이스만 제공한다.

## 구성

| 경로 | 설명 |
|---|---|
| `ptz-kmod/` | Raspberry Pi GPIO18/GPIO19 PWM 기반 Pan/Tilt 커널 모듈 |
| `ptz-kmod/overlays/` | Raspberry Pi device tree overlay 소스 |
| `/dev/afterveda_ptz` | 커널 모듈이 생성하는 PTZ 문자 장치 |

## PTZ 인터페이스

`afterveda_ptz.ko`가 로드되면 `/dev/afterveda_ptz`가 생성된다. 사용자 공간에서는 절대 각도 명령만 쓴다.

```bash
echo "pan=120 tilt=80" | sudo tee /dev/afterveda_ptz
cat /dev/afterveda_ptz
```

응답 형식:

```txt
pan=120 tilt=80
```

ONVIF의 `ContinuousMove`, `RelativeMove`, `Stop`, `GotoHomePosition` 같은 추상 PTZ 명령은 BSP가 아니라 `afterveda-onvif` 애플리케이션에서 실제 `pan`/`tilt` 각도로 변환한다.

## 빠른 빌드

Raspberry Pi에서 현재 실행 중인 커널 headers를 사용해 빌드한다.

```bash
sudo apt update
sudo apt install -y raspberrypi-kernel-headers build-essential device-tree-compiler

cd ~/workspace/afterveda-bsp/ptz-kmod
make
```

빌드 결과:

```txt
afterveda_ptz.ko
afterveda-ptz.dtbo
```

자세한 설치, 로드, 테스트 절차는 [`ptz-kmod/README.md`](ptz-kmod/README.md)를 참고한다.

## ONVIF 연동

`afterveda-onvif`는 ONVIF PTZ 요청을 각도로 변환한 뒤 `/dev/afterveda_ptz`에 기록한다.

```bash
afterveda-onvif \
  --rtsp-uri rtsp://<pi-ip>:8554/live \
  --ptz-device /dev/afterveda_ptz
```

하드웨어 없이 ONVIF 흐름만 확인할 때는 ONVIF 애플리케이션 쪽 dry-run 옵션을 사용한다.
