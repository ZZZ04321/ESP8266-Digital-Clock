### 아두이노 IDE 스케치 파일 열기 안내

스케치 파일을 Arduino IDE로 열 때 폴더 생성 및 파일 이동을 묻는 안내 창이 뜨면 **정상 동작**이므로 **`확인`** 버튼을 눌러 주세요. Arduino IDE가 스케치 이름에 맞는 폴더를 자동으로 생성해 파일을 옮긴 뒤 코드를 엽니다(`취소`를 누르면 파일이 열리지 않을 수 있습니다).

## 시연 영상

아래 링크에서 프로젝트 작동 영상을 확인할 수 있습니다.
https://youtu.be/O1uvJ6BlT-U

# ESP8266 스마트 디지털 시계 & IoT 웹 제어 대시보드

ESP8266 NodeMCU(ESP-12E), 16×2 I2C LCD, DHT11 온습도 센서를 이용해 제작한 **디지털 시계 및 웹 원격 제어 대시보드** 프로젝트입니다.  
추가 버튼이나 부저 없이 기존 하드웨어만으로 Wi-Fi/NTP 시각 동기화, 요일 표시, 실내 환경 상태 판정, 최고·최저 온습도 기록, 스톱워치, 카운트다운 타이머 및 PC/모바일 웹 제어 기능을 구현했습니다.

---

## 📁 프로젝트 파일 구성

| 파일명 | 설명 |
|---|---|
| `digital_clock.ino` | ESP8266에 업로드하는 메인 Arduino 코드 (내장 웹 대시보드 포함) |
| `digital_clock_backup.ino` | 기능 확장 전 원본 디지털 시계 코드 백업 |
| `digital_clock_open.html` | 브라우저에서 `http://clock.local` 또는 저장된 IP로 바로 접속하는 웹 바로가기 |
| `ESP8266_디지털_시계_프로젝트_보고서.docx` | 프로젝트 설계·구현·테스트 정리 MS Word 보고서 |
| `skill.md` | 프로젝트 하드웨어 규칙 및 개발 가이드 문서 |

---

## 🔧 하드웨어 구성 및 핀 연결

- **보드**: ESP8266 NodeMCU 1.0 (ESP-12E Module)
- **디스플레이**: 16×2 I2C LCD + PCF8574T I2C 백팩 (I2C 주소: `0x27`)
- **센서**: DHT11 온습도 센서

| 부품 | ESP8266 핀 | 비고 |
|---|---|---|
| LCD SDA | `D2` | I2C 데이터 |
| LCD SCL | `D1` | I2C 클럭 |
| DHT11 DATA | `D5` | 온습도 데이터 |
| LCD / DHT11 VCC | `3V3` | 3.3V 전원 |
| LCD / DHT11 GND | `GND` | 공통 접지 |

---

## ✨ 주요 기능

1. **실시간 시각 · 날짜 · 요일 표시**
   - Wi-Fi 연결 후 NTP 서버(`pool.ntp.org`, `time.google.com`)를 통해 한국 표준시(UTC+9) 동기화
   - `2026-12-17 THU` 및 `THURSDAY (THU)` 형식의 요일 표시
2. **실내 온습도 측정 및 환경 상태 판정**
   - 2초마다 DHT11 측정 (비정상 값 및 연속 3회 읽기 실패 시 `SENSOR ERR` 표시)
   - 우선순위 판정: `SENSOR ERR` → `TOO COLD` (< 18.0℃) → `TOO HOT` (> 28.0℃) → `TOO DRY` (< 30.0%) → `TOO HUMID` (> 70.0%) → `COMFORT`
3. **최고 · 최저 온습도 기록**
   - 전원이 켜진 동안 RAM에 최고·최저 온도 및 습도 기록 유지
   - 웹 대시보드 버튼 또는 시리얼 모니터(`reset`)로 초기화 가능
4. **스톱워치 & 카운트다운 타이머**
   - `millis()` 기반 비차단 시간 측정 (웹 조작 시 LCD 화면 자동 고정)
   - 스톱워치: 시작, 일시정지, 재개, 초기화 (`MM:SS.d`)
   - 타이머: 시·분·초 설정 및 프리셋(10초~10분), 종료 시 `TIME UP!` 표시
5. **PC / 스마트폰 웹 제어 대시보드 & 내장 도움말**
   - 외부 CDN 없이 ESP8266 `PROGMEM`에서 직접 웹페이지 제공
   - 0.5초마다 자동 갱신, 통신 끊김 시 오류 배너 표시, 6개 항목의 사용자 도움말 탭 내장

---

## 📺 LCD 16×2 화면 구성

부팅 직후 약 10초 동안 비차단(`millis()`) 방식으로 접속 주소(`http://clock.local` 및 실제 IP)를 표시한 뒤, 3초 간격으로 `0~5`번 화면을 자동 순환합니다.

| 번호 | 화면 | 1행 예시 | 2행 예시 |
|---|---|---|---|
| `0` | 시간 및 날짜 | `19:05:12` | `2026-12-17 THU` |
| `1` | 온도 및 습도 | `Temp: 23.5 C` | `Humi: 45.0 %` |
| `2` | 요일 상세 | `Today is` | `THURSDAY (THU)` |
| `3` | 실내 환경 상태 | `Env: COMFORT` | `23.5C / 45.0%` |
| `4` | 최고·최저 온도 | `Temp Max: 25.1C` | `Temp Min: 21.0C` |
| `5` | 최고·최저 습도 | `Humi Max: 52.0%` | `Humi Min: 40.0%` |
| `6` | 스톱워치 | `STOPWATCH  [RUN]` | `00:12.3` |
| `7` | 카운트다운 타이머 | `TIMER     [DONE]` | `TIME UP!` |

---

## 🌐 HTTP API 목록

| 경로 | 파라미터 | 설명 |
|---|---|---|
| `GET /` | - | 대시보드 및 사용 설명 웹페이지 반환 |
| `GET /api/status` | - | 시간, 날짜, 요일, 온습도, 환경 상태, 최고·최저, Wi-Fi/센서 상태, 스톱워치/타이머 JSON 반환 |
| `GET /api/mode` | `cmd=auto \| sw \| tm \| screen&num=0~7 \| reset_minmax` | LCD 화면 전환, 자동 순환 복귀, 최고·최저 초기화 |
| `GET /api/sw` | `cmd=start \| pause \| reset` | 스톱워치 제어 |
| `GET /api/tm` | `cmd=set&sec=초 \| start \| pause \| reset` | 타이머 시간 설정 및 제어 |

---

## 🚀 시작하기 (업로드 및 접속 방법)

1. `digital_clock.ino` 상단의 Wi-Fi `ssid`, `password`가 현재 공유기와 일치하는지 확인합니다.
2. **Arduino IDE**에서 `NodeMCU 1.0 (ESP-12E Module)` 보드와 COM 포트를 선택한 뒤 업로드합니다.
   - 필요 라이브러리: `ESP8266WiFi`, `ESP8266WebServer`, `ESP8266mDNS`, `Wire`, `LiquidCrystal_I2C`, `DHT`
3. 업로드 후 같은 Wi-Fi에 연결된 PC/스마트폰에서 아래 방법 중 하나로 대시보드에 접속합니다.
   - `digital_clock_open.html` 더블클릭 후 **대시보드 바로 열기** 클릭
   - 브라우저 주소창에 `http://clock.local` 또는 LCD/시리얼 모니터(`115200` baud)에 표시된 `http://192.168.x.x` 입력
