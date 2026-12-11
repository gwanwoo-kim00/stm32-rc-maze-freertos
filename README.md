# 자율주행 미로 RC카 (STM32 + FreeRTOS)

초음파 센서 3개로 앞쪽 벽과 통로를 감지해 스스로 미로를 주행하는 RC카입니다. 스마트폰 블루투스 앱으로 수동 조종도 할 수 있고, 버튼이나 앱 명령으로 자동/수동 모드를 바꿉니다. 센서 측정, 블루투스 수신, 주행 판단, 모터 출력을 FreeRTOS Task로 나눠 구현했습니다.

- 기간: 2026.11 (3인 팀 프로젝트, 2026.11.14 실제 미로 주행 시연)
- MCU / 툴: STM32F411RE (NUCLEO-F411RE), STM32CubeIDE, STM32 HAL, FreeRTOS (CMSIS-RTOS v1), C
- 부품: HC-SR04 초음파 센서 x3, L298N 모터 드라이버, DC 모터 x4 (4륜), HC-06 블루투스 모듈, 버튼 x3
- 발표 자료: [docs/stm32-rc-maze-freertos_presentation.pdf](docs/stm32-rc-maze-freertos_presentation.pdf)

<img src="docs/board.jpg" width="420"> <img src="docs/maze_demo.jpg" width="250">

## 시스템 구성

![system architecture](docs/system_architecture.png)

## 동작 모드

| 입력 | 동작 |
|---|---|
| 앱 `A` / BTN0 | 자동 모드 |
| 앱 `M` / BTN1 | 수동 모드 |
| BTN2 (누르는 동안) | 비상 정지 (모드 해제, 다시 A/M 필요) |
| `F` `B` `L` `R` | 전진 / 후진 / 제자리 좌회전 / 제자리 우회전 |
| `G` `I` `H` `J` | 전진+좌 / 전진+우 / 후진+좌 / 후진+우 |
| `S` | 정지 (모드는 유지) |

- 전원 인가 시 정지 상태로 시작, A 또는 M 수신 후 주행
- 모드 전환 주기에는 모터 출력 0
- 수동 명령이 0.5초 동안 없으면 정지 (앱은 버튼을 누르는 동안 명령을 반복 전송)

## FreeRTOS Task 구성

| Task | 우선순위 | 주기 | 역할 |
|---|---|---|---|
| MotorTask | High | 5ms | 최신 출력값으로 PWM, 방향 핀 설정. 비상 정지와 출력 갱신 끊김(100ms) 확인 |
| ControlTask | AboveNormal | 10ms | 입력 스냅샷 복사 → 주행 FSM → 출력값 저장 |
| BluetoothTask | AboveNormal | 5ms | 수신 버퍼에서 명령 문자 해석, 통신 에러 시 수동 명령 정지 |
| ButtonTask | AboveNormal | 5ms | 버튼 3개 디바운싱(20ms), 모드 요청과 비상 정지 |
| UltrasonicTask | Idle | 센서당 60ms | 정면, 왼쪽-앞, 오른쪽-앞 순서로 거리 측정 |

```
ButtonTask ─┐
BluetoothTask ─┼─▶ car_inputs ─▶ ControlTask (FSM) ─▶ car_output ─▶ MotorTask ─▶ L298N
UltrasonicTask ─┘
```

- 주행 FSM은 ControlTask, PWM은 MotorTask만 담당하도록 역할 분리
- Task 간 공유 데이터는 복사하는 순간에만 critical section으로 보호, 초음파 Echo 대기 중에는 잠금 없음
- 센서 측정 중에도 블루투스 명령과 모터 출력이 지연되지 않도록 구성
- 비상 정지는 별도 플래그로 래치, 이후 들어온 주행 명령이 정지를 덮어쓰지 않도록 처리

## 자동 주행 FSM

센서 3개가 모두 앞쪽을 봅니다 (정면 / 왼쪽-앞 / 오른쪽-앞).

```
IDLE/FORWARD ── 정면 < 25cm 또는 옆 < 20cm ──▶ BACK (0.3초 후진)
     │                                            │
     │ 옆 < 40cm → 반대쪽으로 틀며 직진             ▼
     │                                  TURN_LEFT / TURN_RIGHT (더 넓은 쪽으로 제자리 회전)
     │                                            │ 정면 ≥ 40cm, 옆 ≥ 20cm (최소 0.2초, 최대 1.5초)
     └──────────────── IDLE ◀── SETTLE (0.1초 정지) ◀┘
```

- 후진 → 회전 전환 시 한 주기 정지, MotorTask에서도 방향 반전 시 50ms 출력 0 (모터·드라이버 보호)
- 센서 값이 0.5초 넘게 갱신되지 않으면 정지
- Echo 미수신(앞이 뚫려 있거나 반사가 안 되는 물체)은 400cm로 처리
- 거리·속도 기준값은 `Core/Src/app/car_control.h`에서 관리

> 이 저장소의 코드는 위 FSM 기준입니다. 2026.11.14 미로 주행 시연 버전에서는 DECIDE 상태(정지 후 재측정·방향 판단), 100ms 단위 회전 후 재측정, 옆벽 보정, 막힘 감지 후 후진을 추가하고 기준값을 조정했습니다. 자세한 내용은 [발표 자료](docs/stm32-rc-maze-freertos_presentation.pdf) 9~13쪽에 있습니다.

## 드라이버

| 드라이버 | 내용 |
|---|---|
| ultrasonic | TRIG 10us 펄스, Echo 펄스 폭을 DWT 사이클 카운터로 측정, 타임아웃 30ms, 유효 범위 2~400cm |
| bluetooth | USART6 1바이트 수신 인터럽트 → 64바이트 링버퍼. 오버플로나 UART 에러가 나면 버퍼를 비우고 수신 재시작 |
| motor | TIM3 PWM 1kHz (CH1 왼쪽, CH3 오른쪽), IN1~IN4로 방향 제어 |
| button | 내부 Pull-up, 20ms 디바운싱, 눌림 이벤트와 현재 상태 제공 |

## 핀 할당

![pin map](docs/pin_map.png)

| 기능 | 핀 |
|---|---|
| 모터 PWM | PC6 (TIM3_CH1), PC8 (TIM3_CH3) |
| 모터 방향 | PC4, PA7 / PA6, PA5 (IN1, IN2 / IN3, IN4) |
| 정면 센서 | PB10 TRIG, PB4 ECHO |
| 왼쪽 센서 | PA9 TRIG, PA8 ECHO |
| 오른쪽 센서 | PB5 TRIG, PB3 ECHO |
| 블루투스 | PA11 USART6_TX, PA12 USART6_RX |
| 버튼 | PC0 (자동), PC1 (수동), PC2 (비상 정지) |

## 트러블슈팅

| 현상 | 원인 | 해결 |
|---|---|---|
| 앱 버튼에서 손을 떼면 수동 모드까지 꺼짐 | 앱이 손을 뗄 때마다 `S`를 보내는데, `S`를 모드 해제로 처리함 | `S`는 정지만 하고 모드는 유지. 자동 모드에서는 `S` 무시 |
| 벽 앞에서 자동 모드가 꺼짐 | 막히면 모드를 해제하도록 되어 있었음 | 0.3초 후진 후 더 넓은 쪽으로 제자리 회전 |
| 앞이 뚫린 곳에서 모드가 꺼짐 | Echo가 돌아오지 않는 측정 실패를 에러로 처리함 | 측정 실패는 먼 거리(400cm)로 처리, 센서 Task가 멈춘 경우만 정지 |
| 낮은 속도에서 출발을 못 함 | L298N 내부에서 전압이 2V 정도 떨어져 모터 전압이 부족 | 속도 기준을 올림 (35% → 현재 80%) |
| 버튼 입력이 불안정함 | 입력 핀이 떠 있었음 | PC0~PC2 내부 Pull-up 설정 |
| 통신 에러가 나면 비상 정지됨 | 에러를 비상 정지로 처리함 | 수동 명령만 정지하고 수신을 재시작 |

## 아쉬운 점과 개선할 점

- 회전을 시간과 거리값으로만 판단해 회전 각도 편차 발생 → 엔코더·자이로 기반 보정
- 센서 고장, 블루투스 연결 끊김 시 안전 정지 보강
- 벽 회피 방식에서 위치 추정·지도 기반 탐색으로 확장

## 폴더

```
Core/Src/app/        주행 FSM (car_control), Task 공통 헤더
Core/Src/driver/     ultrasonic, bluetooth, motor, button
Core/Src/freertos.c  Task 본문 (Button, Ultrasonic, Bluetooth, Control, Motor)
Core/Src/main.c      CubeMX 초기화, Task 생성
docs/                사진, 시스템 구성도, 핀 맵
2026.11.16_AutoDrive.ioc   CubeMX 핀, 클럭, FreeRTOS 설정
```

## 실행

1. STM32CubeIDE에서 File > Import > Existing Projects into Workspace로 이 폴더를 불러오기
2. 빌드 후 NUCLEO-F411RE에 다운로드
3. 블루투스 앱에서 HC-06에 연결한 뒤 `M`(수동) 또는 `A`(자동) 전송
