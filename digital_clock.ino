
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266mDNS.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <time.h>
#include <string.h>

// Wi-Fi 설정
const char* ssid = "403CLASS";
const char* password = "403CLASS";

// LCD 설정
LiquidCrystal_I2C lcd(0x27, 16, 2);

// DHT11 설정
#define DHTPIN D5
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// 웹 서버 설정 (포트 80)
ESP8266WebServer server(80);

// 화면 전환 변수
unsigned long previousMillis = 0;
unsigned long lcdUpdateMillis = 0;

int screenMode = 0;
const int AUTO_SCREENS = 6;         // 자동 순환 화면 개수 (0~5: 시계, 온습도, 요일, 실내 환경, 최고·최저 온도, 최고·최저 습도)
bool autoSwitch = true;             // true면 3초마다 자동 전환, false면 스톱워치/타이머 화면 고정

// 부팅 직후 IP 안내 화면 비차단(millis) 타이머
bool showBootIp = true;
unsigned long bootIpStartMillis = 0;
const unsigned long BOOT_IP_DURATION = 10000; // 10초(10000ms) 동안 IP 표시

// 요일 배열
const char* WEEKDAYS_SHORT[] = {
  "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
};

const char* WEEKDAYS_FULL[] = {
  "SUNDAY", "MONDAY", "TUESDAY",
  "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"
};

// 온습도 저장 변수
float temperature = 0;
float humidity = 0;

bool hasValidDht = false;
int dhtFailCount = 0;
bool timeReady = false;

// 최고·최저 온습도 기록 변수 (전원이 켜진 동안만 RAM에 유지)
bool hasMinMaxRecord = false;
float maxTemp = 0;
float minTemp = 0;
float maxHumi = 0;
float minHumi = 0;

// 최고·최저 온습도 기록 초기화 함수
void resetMinMaxRecords() {
  hasMinMaxRecord = false;
  maxTemp = 0;
  minTemp = 0;
  maxHumi = 0;
  minHumi = 0;
}

// ---------------- 스톱워치 & 카운트다운 타이머 변수 ----------------
bool swRunning = false;
unsigned long swStartMillis = 0;
unsigned long swAccumulatedMs = 0;

bool tmRunning = false;
bool tmFinished = false;
unsigned long tmTargetMs = 60000;   // 기본 타이머 설정: 60초 (1분)
unsigned long tmStartMillis = 0;
unsigned long tmElapsedMs = 0;

unsigned long getStopwatchMs() {
  if (swRunning) {
    return swAccumulatedMs + (millis() - swStartMillis);
  }
  return swAccumulatedMs;
}

void stopwatchStart() {
  if (!swRunning) {
    swStartMillis = millis();
    swRunning = true;
  }
  autoSwitch = false;
  screenMode = 6;
}

void stopwatchPause() {
  if (swRunning) {
    swAccumulatedMs += (millis() - swStartMillis);
    swRunning = false;
  }
  autoSwitch = false;
  screenMode = 6;
}

void stopwatchReset() {
  swRunning = false;
  swAccumulatedMs = 0;
  autoSwitch = false;
  screenMode = 6;
}

unsigned long getTimerRemainingMs() {
  if (tmFinished) {
    return 0;
  }
  unsigned long elapsed = tmElapsedMs;
  if (tmRunning) {
    elapsed += (millis() - tmStartMillis);
  }
  if (elapsed >= tmTargetMs) {
    return 0;
  }
  return tmTargetMs - elapsed;
}

void timerSetSeconds(unsigned long sec) {
  if (sec < 1) sec = 1;
  if (sec > 359999UL) sec = 359999UL; // 최대 99시간 59분 59초
  tmRunning = false;
  tmFinished = false;
  tmElapsedMs = 0;
  tmTargetMs = sec * 1000UL;
  autoSwitch = false;
  screenMode = 7;
}

void timerStart() {
  if (tmFinished) {
    tmElapsedMs = 0;
    tmFinished = false;
  }
  if (!tmRunning && tmTargetMs > 0) {
    tmStartMillis = millis();
    tmRunning = true;
  }
  autoSwitch = false;
  screenMode = 7;
}

void timerPause() {
  if (tmRunning) {
    tmElapsedMs += (millis() - tmStartMillis);
    tmRunning = false;
  }
  autoSwitch = false;
  screenMode = 7;
}

void timerReset() {
  tmRunning = false;
  tmFinished = false;
  tmElapsedMs = 0;
  autoSwitch = false;
  screenMode = 7;
}

// ---------------- PC/모바일 웹 제어 대시보드 HTML (PROGMEM으로 메모리 절약) ----------------
static const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ko">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>ESP8266 디지털 시계 제어 대시보드</title>
<style>
  :root { --bg:#f1f5f9; --card:#ffffff; --txt:#0f172a; --sub:#475569; --pri:#2563eb; --ok:#16a34a; --warn:#d97706; --err:#dc2626; --bd:#e2e8f0; }
  * { box-sizing:border-box; }
  body { font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:14px; line-height:1.5; }
  .wrap { max-width:980px; margin:0 auto; }
  header { background:var(--card); border:1px solid var(--bd); border-radius:14px; padding:14px 18px; margin-bottom:14px; display:flex; flex-wrap:wrap; align-items:center; justify-content:space-between; gap:10px; box-shadow:0 2px 6px rgba(15,23,42,.04); }
  .title { font-size:19px; font-weight:700; margin:0; }
  .hdr-right { display:flex; flex-wrap:wrap; align-items:center; gap:8px; }
  .conn { font-size:13px; font-weight:600; padding:5px 10px; border-radius:999px; background:#dcfce7; color:#166534; }
  .conn.off { background:#fee2e2; color:#991b1b; }
  .tabs { display:flex; gap:6px; }
  .tab { border:1px solid var(--bd); background:#f8fafc; color:var(--txt); padding:8px 14px; border-radius:9px; font-size:14px; font-weight:600; cursor:pointer; }
  .tab.active { background:var(--pri); color:#fff; border-color:var(--pri); }
  .alert { background:#fee2e2; color:#991b1b; border:1px solid #fecaca; padding:10px 14px; border-radius:10px; margin-bottom:14px; font-size:14px; font-weight:600; display:none; }
  .grid { display:grid; grid-template-columns:repeat(auto-fit,minmax(290px,1fr)); gap:14px; }
  .card { background:var(--card); border:1px solid var(--bd); border-radius:14px; padding:16px; box-shadow:0 2px 6px rgba(15,23,42,.04); }
  .card h2 { font-size:15px; margin:0 0 12px; color:var(--sub); border-bottom:1px solid var(--bd); padding-bottom:8px; display:flex; justify-content:space-between; align-items:center; }
  .big { font-size:32px; font-weight:800; letter-spacing:.5px; font-variant-numeric:tabular-nums; margin:4px 0; }
  .row { font-size:14px; color:var(--sub); margin:6px 0; }
  .row b { color:var(--txt); }
  .badge { display:inline-block; padding:3px 9px; border-radius:6px; font-size:12px; font-weight:700; background:#e2e8f0; color:#1e293b; }
  .b-ok { background:#dcfce7; color:#166534; }
  .b-warn { background:#fef3c7; color:#92400e; }
  .b-err { background:#fee2e2; color:#991b1b; }
  .b-pri { background:#dbeafe; color:#1e40af; }
  .btns { display:flex; flex-wrap:wrap; gap:8px; margin-top:10px; }
  button { border:none; border-radius:9px; padding:10px 13px; font-size:13px; font-weight:600; cursor:pointer; background:var(--pri); color:#fff; transition:opacity .15s; }
  button:hover { opacity:.9; }
  button:disabled { opacity:.5; cursor:not-allowed; }
  button.sec { background:#64748b; }
  button.ok { background:var(--ok); }
  button.warn { background:var(--warn); }
  button.err { background:var(--err); }
  button.active-mode { outline:3px solid #93c5fd; background:#1d4ed8; }
  .hms { display:flex; flex-wrap:wrap; align-items:center; gap:6px; margin-top:10px; }
  .hms input { width:64px; padding:8px; border:1px solid #cbd5e1; border-radius:8px; font-size:14px; text-align:center; }
  .msg { font-size:12px; color:var(--err); margin-top:6px; min-height:18px; font-weight:600; }
  .help-sec { background:var(--card); border:1px solid var(--bd); border-radius:14px; padding:18px; margin-bottom:12px; }
  .help-sec h3 { margin:0 0 10px; font-size:16px; color:var(--pri); }
  .help-sec ul, .help-sec ol { margin:6px 0 0 18px; padding:0; font-size:14px; color:#334155; }
  .help-sec li { margin-bottom:6px; }
  .hide { display:none; }
  code { background:#f1f5f9; padding:2px 6px; border-radius:4px; font-size:13px; }
</style>
</head>
<body>
<div class="wrap">
  <header>
    <h1 class="title">ESP8266 디지털 시계 대시보드</h1>
    <div class="hdr-right">
      <span id="connBadge" class="conn off">연결 확인 중...</span>
      <div class="tabs">
        <button id="tabDash" class="tab active" onclick="showTab('dash')">대시보드</button>
        <button id="tabHelp" class="tab" onclick="showTab('help')">사용 설명 &amp; 도움말</button>
      </div>
    </div>
  </header>

  <div id="errBanner" class="alert">ESP8266과 통신할 수 없습니다. 전원, Wi-Fi 연결, IP 주소를 확인하세요.</div>

  <div id="viewDash">
    <div class="grid">
      <div class="card">
        <h2><span>현재 시간 · 날짜</span><span id="wifiBadge" class="badge">--</span></h2>
        <div class="big" id="clock">--:--:--</div>
        <div class="row">날짜: <b id="date">---- -- --</b></div>
        <div class="row">요일: <b id="wday">---</b></div>
        <div class="row">장치 IP: <b id="ipAddr">--</b> (신호: <b id="rssi">--</b> dBm)</div>
      </div>

      <div class="card">
        <h2><span>온습도 · 실내 환경</span><span id="envBadge" class="badge">--</span></h2>
        <div class="row">실시간 온도: <b style="font-size:22px" id="temp">--.-</b> °C</div>
        <div class="row">실시간 습도: <b style="font-size:22px" id="humi">--.-</b> %</div>
        <div id="sensorWarn" class="msg"></div>
        <div class="row" style="border-top:1px solid var(--bd);padding-top:8px;margin-top:8px">
          최고 / 최저 온도: <b id="tmax">--.-</b> / <b id="tmin">--.-</b> °C<br>
          최고 / 최저 습도: <b id="hmax">--.-</b> / <b id="hmin">--.-</b> %
        </div>
        <div class="btns">
          <button class="err" onclick="sendCmd('/api/mode?cmd=reset_minmax')">최고·최저 기록 초기화</button>
        </div>
      </div>

      <div class="card">
        <h2><span>LCD 화면 원격 제어</span><span id="lcdBadge" class="badge b-pri">자동 순환</span></h2>
        <div class="row">버튼을 누르면 실제 LCD 화면이 즉시 바뀝니다.</div>
        <div class="btns">
          <button id="mAuto" class="ok" onclick="sendCmd('/api/mode?cmd=auto')">자동 순환</button>
          <button id="m0" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=0')">시간/날짜</button>
          <button id="m1" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=1')">온습도</button>
          <button id="m2" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=2')">요일</button>
          <button id="m3" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=3')">실내환경</button>
          <button id="m4" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=4')">최고/최저 온도</button>
          <button id="m5" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=5')">최고/최저 습도</button>
          <button id="m6" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=6')">스톱워치</button>
          <button id="m7" class="sec" onclick="sendCmd('/api/mode?cmd=screen&num=7')">타이머</button>
        </div>
      </div>

      <div class="card">
        <h2><span>스톱워치 원격 제어</span><span id="swBadge" class="badge">STOP</span></h2>
        <div class="big" id="swTime">00:00.0</div>
        <div class="row">조작 시 LCD가 스톱워치 화면으로 고정됩니다.</div>
        <div class="btns">
          <button class="ok" onclick="sendCmd('/api/sw?cmd=start')">시작</button>
          <button class="warn" onclick="sendCmd('/api/sw?cmd=pause')">일시정지</button>
          <button onclick="sendCmd('/api/sw?cmd=start')">재개</button>
          <button class="err" onclick="sendCmd('/api/sw?cmd=reset')">초기화</button>
        </div>
      </div>

      <div class="card">
        <h2><span>카운트다운 타이머 제어</span><span id="tmBadge" class="badge">WAIT</span></h2>
        <div class="big" id="tmTime">01:00</div>
        <div class="btns">
          <button class="sec" onclick="setPreset(10)">10초</button>
          <button class="sec" onclick="setPreset(30)">30초</button>
          <button class="sec" onclick="setPreset(60)">1분</button>
          <button class="sec" onclick="setPreset(300)">5분</button>
          <button class="sec" onclick="setPreset(600)">10분</button>
        </div>
        <div class="hms">
          <input type="number" id="inH" min="0" max="99" value="0">시
          <input type="number" id="inM" min="0" max="59" value="1">분
          <input type="number" id="inS" min="0" max="59" value="0">초
          <button onclick="applyTimer()">시간 설정</button>
        </div>
        <div id="tmMsg" class="msg"></div>
        <div class="btns">
          <button class="ok" onclick="sendCmd('/api/tm?cmd=start')">시작</button>
          <button class="warn" onclick="sendCmd('/api/tm?cmd=pause')">일시정지</button>
          <button onclick="sendCmd('/api/tm?cmd=start')">재개</button>
          <button class="err" onclick="sendCmd('/api/tm?cmd=reset')">초기화</button>
        </div>
      </div>
    </div>
  </div>

  <div id="viewHelp" class="hide">
    <div class="help-sec">
      <h3>1. 웹사이트 접속 방법</h3>
      <ol>
        <li><b>같은 Wi-Fi 연결:</b> ESP8266에 설정된 공유기와 같은 Wi-Fi에 컴퓨터 또는 스마트폰을 연결합니다.</li>
        <li><b>LCD에서 IP 확인:</b> ESP8266 전원을 켜면 잠시 후 LCD에 <code>Web Control IP: 192.168.x.x</code>가 2.5초간 표시됩니다.</li>
        <li><b>시리얼 모니터에서 IP 확인:</b> Arduino IDE에서 <code>툴 &gt; 시리얼 모니터</code>를 열고 통신 속도를 <code>115200</code>으로 맞추면 <code>Web Control URL: http://192.168.x.x</code>가 출력됩니다.</li>
        <li><b>브라우저 접속:</b> Chrome 등 웹 브라우저 주소창에 확인한 IP 주소(예: <code>http://192.168.0.15</code>)를 입력하면 대시보드가 열립니다.</li>
      </ol>
    </div>

    <div class="help-sec">
      <h3>2. 메인 대시보드 사용 방법</h3>
      <ul>
        <li><b>현재 시간 및 날짜:</b> 인터넷(NTP 서버)과 동기화된 한국 표준시(UTC+9)와 오늘 날짜, 요일을 표시합니다.</li>
        <li><b>온도 및 습도:</b> DHT11 센서가 2초마다 측정한 실내 온도와 습도를 자동 갱신합니다.</li>
        <li><b>실내 환경 상태 의미:</b> <code>COMFORT</code>(쾌적), <code>TOO COLD</code>(추움: 18°C 미만), <code>TOO HOT</code>(더움: 28°C 초과), <code>TOO DRY</code>(건조: 30% 미만), <code>TOO HUMID</code>(습함: 70% 초과), <code>SENSOR ERR</code>(센서 오류).</li>
        <li><b>최고·최저 온습도 기록:</b> 전원이 켜진 동안 가장 높았던 값과 낮았던 값을 자동 저장합니다. 초기화 버튼으로 다시 측정할 수 있습니다.</li>
      </ul>
    </div>

    <div class="help-sec">
      <h3>3. LCD 원격 제어 사용 방법</h3>
      <ul>
        <li><b>화면 변경:</b> 원하는 화면 버튼(시간/날짜, 온습도, 요일 등)을 누르면 실제 LCD가 해당 화면으로 즉시 고정됩니다.</li>
        <li><b>자동 순환 복귀:</b> <b>자동 순환</b> 버튼을 누르면 다시 3초 간격으로 기본 화면들이 순서대로 전환됩니다.</li>
        <li><b>웹과 LCD의 관계:</b> 웹사이트의 선택은 ESP8266에 즉시 전달되어 실제 LCD와 웹 화면 상태가 동일하게 유지됩니다.</li>
      </ul>
    </div>

    <div class="help-sec">
      <h3>4. 스톱워치 사용 방법</h3>
      <ul>
        <li><b>시작 / 일시정지:</b> <b>시작</b>을 누르면 0.1초 단위로 시간이 올라가며 LCD도 스톱워치 화면에 고정됩니다. <b>일시정지</b>를 누르면 현재 시간이 멈춥니다.</li>
        <li><b>재개 / 초기화:</b> 멈춘 상태에서 <b>재개</b>를 누르면 이어서 측정하고, <b>초기화</b>를 누르면 <code>00:00.0</code>으로 돌아갑니다.</li>
      </ul>
    </div>

    <div class="help-sec">
      <h3>5. 타이머 사용 방법</h3>
      <ul>
        <li><b>시간 설정:</b> 빠른 버튼(10초~10분)을 누르거나 <b>시 / 분 / 초</b>를 직접 입력한 뒤 <b>시간 설정</b> 버튼을 누릅니다. (음수나 0초는 입력할 수 없습니다.)</li>
        <li><b>시작 / 일시정지 / 재개 / 초기화:</b> 시작을 누르면 남은 시간이 1초씩 줄어들며, 일시정지 후 재개할 수 있습니다.</li>
        <li><b>종료 확인:</b> 남은 시간이 0이 되면 웹사이트와 LCD 모두 <code>TIME UP!</code> 완료 상태가 표시됩니다.</li>
      </ul>
    </div>

    <div class="help-sec">
      <h3>6. 연결 문제 해결</h3>
      <ul>
        <li><b>웹사이트에 접속되지 않을 때:</b> 컴퓨터/스마트폰이 ESP8266과 같은 Wi-Fi 공유기에 연결되어 있는지 확인하고, 주소창에 <code>https://</code>가 아닌 <code>http://</code>로 입력했는지 확인하세요.</li>
        <li><b>IP 주소를 찾을 수 없을 때:</b> Arduino IDE 시리얼 모니터(115200)를 연 상태에서 ESP8266의 <code>RST</code> 버튼을 누르면 부팅 시 IP 주소가 다시 출력됩니다.</li>
        <li><b>온습도가 표시되지 않을 때:</b> DHT11 센서의 <code>DATA(D5)</code>, <code>3V3</code>, <code>GND</code> 점퍼 와이어가 헐겁지 않은지 확인하세요.</li>
        <li><b>LCD 화면이 바뀌지 않을 때:</b> 대시보드 상단 배지가 <b>연결 끊김</b>인지 확인하세요. 스톱워치/타이머 조작 중에는 자동 순환이 멈추므로 <b>자동 순환</b> 버튼을 눌러 주세요.</li>
        <li><b>스톱워치·타이머가 동작하지 않을 때:</b> 타이머는 1초 이상 시간이 설정되어 있어야 시작됩니다. 빠르게 여러 번 누르지 말고 0.5초 간격으로 눌러 주세요.</li>
        <li><b>Wi-Fi가 끊어진 경우:</b> 공유기 전원을 확인하세요. ESP8266은 자동 재연결을 시도하며, 복구되지 않으면 보드의 <code>RST</code> 버튼을 눌러 재부팅하세요.</li>
      </ul>
    </div>
  </div>
</div>

<script>
let busy = false;
function showTab(t) {
  const isD = (t === 'dash');
  document.getElementById('viewDash').className = isD ? '' : 'hide';
  document.getElementById('viewHelp').className = isD ? 'hide' : '';
  document.getElementById('tabDash').className = 'tab' + (isD ? ' active' : '');
  document.getElementById('tabHelp').className = 'tab' + (isD ? '' : ' active');
}
async function sendCmd(url) {
  if (busy) return;
  busy = true;
  try {
    await fetch(url);
    await refresh();
  } catch (e) {
    setOffline(true);
  } finally {
    setTimeout(() => { busy = false; }, 120);
  }
}
function setPreset(sec) {
  document.getElementById('inH').value = Math.floor(sec / 3600);
  document.getElementById('inM').value = Math.floor((sec % 3600) / 60);
  document.getElementById('inS').value = sec % 60;
  document.getElementById('tmMsg').textContent = '';
  sendCmd('/api/tm?cmd=set&sec=' + sec);
}
function applyTimer() {
  const h = Number(document.getElementById('inH').value);
  const m = Number(document.getElementById('inM').value);
  const s = Number(document.getElementById('inS').value);
  const msg = document.getElementById('tmMsg');
  if (!Number.isInteger(h) || !Number.isInteger(m) || !Number.isInteger(s) || h < 0 || m < 0 || s < 0 || h > 99 || m > 59 || s > 59) {
    msg.textContent = '시(0~99), 분(0~59), 초(0~59) 범위의 정수를 입력하세요.';
    return;
  }
  const total = h * 3600 + m * 60 + s;
  if (total < 1) {
    msg.textContent = '최소 1초 이상 설정해야 합니다.';
    return;
  }
  msg.textContent = '';
  sendCmd('/api/tm?cmd=set&sec=' + total);
}
function fmtSw(ms) {
  const ts = Math.floor(ms / 1000);
  const m = Math.floor(ts / 60), s = ts % 60, t = Math.floor((ms % 1000) / 100);
  return String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0') + '.' + t;
}
function fmtTm(ms) {
  const ts = Math.ceil(ms / 1000);
  const h = Math.floor(ts / 3600), m = Math.floor((ts % 3600) / 60), s = ts % 60;
  if (h > 0) return String(h).padStart(2,'0') + ':' + String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0');
  return String(m).padStart(2,'0') + ':' + String(s).padStart(2,'0');
}
function setOffline(off) {
  const b = document.getElementById('connBadge');
  const a = document.getElementById('errBanner');
  if (off) {
    b.textContent = '연결 끊김';
    b.className = 'conn off';
    a.style.display = 'block';
    document.getElementById('wifiBadge').textContent = 'OFFLINE';
    document.getElementById('wifiBadge').className = 'badge b-err';
  } else {
    b.textContent = 'ESP8266 연결됨';
    b.className = 'conn';
    a.style.display = 'none';
  }
}
async function refresh() {
  const ac = new AbortController();
  const tid = setTimeout(() => ac.abort(), 2500);
  try {
    const r = await fetch('/api/status', { signal: ac.signal });
    clearTimeout(tid);
    if (!r.ok) throw new Error('HTTP');
    const d = await r.json();
    setOffline(false);

    document.getElementById('clock').textContent = d.time;
    document.getElementById('date').textContent = d.date;
    document.getElementById('wday').textContent = d.wday;
    document.getElementById('ipAddr').textContent = d.ip;
    document.getElementById('rssi').textContent = d.rssi;
    document.getElementById('wifiBadge').textContent = d.wifi ? 'Wi-Fi 정상' : 'Wi-Fi 재연결 중';
    document.getElementById('wifiBadge').className = d.wifi ? 'badge b-ok' : 'badge b-warn';

    const sWarn = document.getElementById('sensorWarn');
    if (d.dhtOk) {
      document.getElementById('temp').textContent = d.temp;
      document.getElementById('humi').textContent = d.humi;
      sWarn.textContent = '';
    } else {
      document.getElementById('temp').textContent = '오류';
      document.getElementById('humi').textContent = '오류';
      sWarn.textContent = 'DHT11 센서 응답 없음 (배선 또는 센서 확인 필요)';
    }
    const eb = document.getElementById('envBadge');
    eb.textContent = d.env;
    eb.className = 'badge ' + (d.env === 'COMFORT' ? 'b-ok' : (d.env === 'SENSOR ERR' ? 'b-err' : 'b-warn'));

    document.getElementById('tmax').textContent = d.tmax;
    document.getElementById('tmin').textContent = d.tmin;
    document.getElementById('hmax').textContent = d.hmax;
    document.getElementById('hmin').textContent = d.hmin;

    const names = ['시간/날짜','온습도','요일','실내환경','최고/최저 온도','최고/최저 습도','스톱워치','타이머'];
    document.getElementById('lcdBadge').textContent = d.auto ? ('자동 순환 (' + (names[d.mode] || '') + ')') : ('고정: ' + (names[d.mode] || ''));
    document.getElementById('mAuto').className = d.auto ? 'ok active-mode' : 'ok';
    for (let i = 0; i < 8; i++) {
      document.getElementById('m' + i).className = (!d.auto && d.mode === i) ? 'active-mode' : 'sec';
    }

    document.getElementById('swTime').textContent = fmtSw(d.swMs);
    const swb = document.getElementById('swBadge');
    swb.textContent = d.swRun ? 'RUN' : (d.swMs > 0 ? 'PAUSE' : 'STOP');
    swb.className = 'badge ' + (d.swRun ? 'b-ok' : (d.swMs > 0 ? 'b-warn' : ''));

    document.getElementById('tmTime').textContent = d.tmDone ? 'TIME UP!' : fmtTm(d.tmMs);
    const tmb = document.getElementById('tmBadge');
    tmb.textContent = d.tmDone ? 'DONE' : (d.tmRun ? 'RUN' : (d.tmEl > 0 ? 'PAUSE' : 'WAIT'));
    tmb.className = 'badge ' + (d.tmDone ? 'b-err' : (d.tmRun ? 'b-ok' : (d.tmEl > 0 ? 'b-warn' : '')));
  } catch (e) {
    clearTimeout(tid);
    setOffline(true);
  }
}
setInterval(refresh, 500);
refresh();
</script>
</body>
</html>
)rawliteral";

void setupWebServer() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/api/status", HTTP_GET, []() {
    char timeBuf[16] = "--:--:--";
    char dateBuf[16] = "---- -- --";
    char wdayBuf[20] = "---";
    if (timeReady) {
      time_t now = time(nullptr);
      struct tm timeInfo;
      localtime_r(&now, &timeInfo);
      snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
      snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", timeInfo.tm_year + 1900, timeInfo.tm_mon + 1, timeInfo.tm_mday);
      snprintf(wdayBuf, sizeof(wdayBuf), "%s (%s)", WEEKDAYS_FULL[timeInfo.tm_wday], WEEKDAYS_SHORT[timeInfo.tm_wday]);
    }

    bool dhtOk = hasValidDht && (dhtFailCount < 3);
    char tempBuf[10] = "--.-";
    char humiBuf[10] = "--.-";
    if (dhtOk) {
      snprintf(tempBuf, sizeof(tempBuf), "%.1f", temperature);
      snprintf(humiBuf, sizeof(humiBuf), "%.1f", humidity);
    }

    char tMaxBuf[10] = "--.-", tMinBuf[10] = "--.-";
    char hMaxBuf[10] = "--.-", hMinBuf[10] = "--.-";
    if (hasMinMaxRecord) {
      snprintf(tMaxBuf, sizeof(tMaxBuf), "%.1f", maxTemp);
      snprintf(tMinBuf, sizeof(tMinBuf), "%.1f", minTemp);
      snprintf(hMaxBuf, sizeof(hMaxBuf), "%.1f", maxHumi);
      snprintf(hMinBuf, sizeof(hMinBuf), "%.1f", minHumi);
    }

    char json[480];
    snprintf(json, sizeof(json),
             "{\"time\":\"%s\",\"date\":\"%s\",\"wday\":\"%s\","
             "\"temp\":\"%s\",\"humi\":\"%s\",\"dhtOk\":%s,\"env\":\"%s\","
             "\"tmax\":\"%s\",\"tmin\":\"%s\",\"hmax\":\"%s\",\"hmin\":\"%s\","
             "\"wifi\":%s,\"ip\":\"%s\",\"rssi\":%d,"
             "\"auto\":%s,\"mode\":%d,"
             "\"swMs\":%lu,\"swRun\":%s,"
             "\"tmMs\":%lu,\"tmRun\":%s,\"tmDone\":%s,\"tmEl\":%lu}",
             timeBuf, dateBuf, wdayBuf,
             tempBuf, humiBuf, dhtOk ? "true" : "false", getEnvironmentStatus(),
             tMaxBuf, tMinBuf, hMaxBuf, hMinBuf,
             (WiFi.status() == WL_CONNECTED) ? "true" : "false",
             WiFi.localIP().toString().c_str(), WiFi.RSSI(),
             autoSwitch ? "true" : "false", screenMode,
             getStopwatchMs(), swRunning ? "true" : "false",
             getTimerRemainingMs(), tmRunning ? "true" : "false", tmFinished ? "true" : "false", tmElapsedMs);

    server.send(200, "application/json", json);
  });

  server.on("/api/sw", HTTP_GET, []() {
    String cmd = server.arg("cmd");
    if (cmd == "start") stopwatchStart();
    else if (cmd == "pause") stopwatchPause();
    else if (cmd == "reset") stopwatchReset();
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/tm", HTTP_GET, []() {
    String cmd = server.arg("cmd");
    if (cmd == "start") timerStart();
    else if (cmd == "pause") timerPause();
    else if (cmd == "reset") timerReset();
    else if (cmd == "set") {
      long sec = server.arg("sec").toInt();
      if (sec >= 1) timerSetSeconds((unsigned long)sec);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/mode", HTTP_GET, []() {
    String cmd = server.arg("cmd");
    if (cmd == "auto") {
      autoSwitch = true;
      screenMode = 0;
      previousMillis = millis();
    } else if (cmd == "sw") {
      autoSwitch = false;
      screenMode = 6;
    } else if (cmd == "tm") {
      autoSwitch = false;
      screenMode = 7;
    } else if (cmd == "screen") {
      int num = server.arg("num").toInt();
      if (num >= 0 && num <= 7) {
        autoSwitch = false;
        screenMode = num;
      }
    } else if (cmd == "reset_minmax") {
      resetMinMaxRecords();
    }
    server.send(200, "text/plain", "OK");
  });
}

// timeReady는 위쪽 전역 변수 영역에서 선언함

// LCD 출력 함수
void printLcdLine(uint8_t row, const char* text) {
  char buf[17];

  snprintf(buf, sizeof(buf), "%-16.16s", text);

  lcd.setCursor(0, row);
  lcd.print(buf);
}

// 실내 환경 상태 판정 함수
const char* getEnvironmentStatus() {

  // 센서 오류 확인
  if (!hasValidDht || dhtFailCount >= 3) {
    return "SENSOR ERR";
  }

  // 온도 판정
  if (temperature < 18.0) {
    return "TOO COLD";
  }

  if (temperature > 28.0) {
    return "TOO HOT";
  }

  // 습도 판정
  if (humidity < 30.0) {
    return "TOO DRY";
  }

  if (humidity > 70.0) {
    return "TOO HUMID";
  }

  // 위 조건에 해당하지 않으면 쾌적
  return "COMFORT";
}

void setup() {

  Serial.begin(115200);

  // LCD 시작
  Wire.begin(D2, D1);

  lcd.init();
  lcd.backlight();

  // DHT11 시작
  dht.begin();

  lcd.setCursor(0, 0);
  lcd.print("Digital Clock");

  lcd.setCursor(0, 1);
  lcd.print("Connecting WiFi");

  // Wi-Fi 연결 (끊김 시 자동 재연결 활성화)
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  // 한국 표준시 설정
  configTime(
    9 * 3600,
    0,
    "pool.ntp.org",
    "time.google.com"
  );

  // 시간 수신 대기
  time_t now = time(nullptr);

  while (now < 1700000000) {
    delay(500);
    now = time(nullptr);
  }

  timeReady = true;

  // PC 웹 제어용 서버 및 mDNS(http://clock.local) 시작
  setupWebServer();
  server.begin();
  if (MDNS.begin("clock")) {
    MDNS.addService("http", "tcp", 80);
    Serial.println("mDNS URL: http://clock.local");
  }
  Serial.print("Web Control URL: http://");
  Serial.println(WiFi.localIP());

  // 부팅 직후 10초 동안 LCD에 접속 주소 표시 (delay 대신 millis 비차단 방식 사용)
  lcd.clear();
  printLcdLine(0, "http://clock.local");
  printLcdLine(1, WiFi.localIP().toString().c_str());
  bootIpStartMillis = millis();
  showBootIp = true;
}

void loop() {

  // mDNS 및 PC 웹 브라우저 요청 처리
  MDNS.update();
  server.handleClient();

  unsigned long currentMillis = millis();

  // 타이머 종료 체크
  if (tmRunning && getTimerRemainingMs() == 0) {
    tmRunning = false;
    tmFinished = true;
    tmElapsedMs = tmTargetMs;
  }

  // 시리얼 모니터 명령 확인 (웹 외에 시리얼로도 테스트 가능)
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.equalsIgnoreCase("reset")) {
      resetMinMaxRecords();
      Serial.println("Min/Max records reset!");
    } else if (cmd.equalsIgnoreCase("auto")) {
      autoSwitch = true;
      screenMode = 0;
      previousMillis = currentMillis;
    } else if (cmd.equalsIgnoreCase("sw start")) {
      stopwatchStart();
    } else if (cmd.equalsIgnoreCase("sw pause")) {
      stopwatchPause();
    } else if (cmd.equalsIgnoreCase("sw reset")) {
      stopwatchReset();
    } else if (cmd.equalsIgnoreCase("tm start")) {
      timerStart();
    } else if (cmd.equalsIgnoreCase("tm pause")) {
      timerPause();
    } else if (cmd.equalsIgnoreCase("tm reset")) {
      timerReset();
    } else if (cmd.startsWith("tm ")) {
      unsigned long sec = cmd.substring(3).toInt();
      if (sec > 0) timerSetSeconds(sec);
    }
  }

  // 부팅 직후 IP 안내 화면(10초) 종료 여부 확인
  if (showBootIp) {
    if (!autoSwitch || (currentMillis - bootIpStartMillis >= BOOT_IP_DURATION)) {
      showBootIp = false;
      previousMillis = currentMillis;
      if (autoSwitch) {
        screenMode = 0;
      }
    }
  }

  // 3초마다 화면 전환 (IP 안내 중이 아니고, 스톱워치/타이머 고정 중이 아닐 때만)
  if (!showBootIp && autoSwitch && (currentMillis - previousMillis >= 3000)) {

    previousMillis = currentMillis;

    screenMode = (screenMode + 1) % AUTO_SCREENS;
  }

  // 온습도 측정 (2초마다)
  static unsigned long sensorMillis = 0;

  if (currentMillis - sensorMillis >= 2000) {

    sensorMillis = currentMillis;

    float newHumidity = dht.readHumidity();
    float newTemperature = dht.readTemperature();

    if (!isnan(newHumidity) &&
        !isnan(newTemperature) &&
        newTemperature >= -10.0 &&
        newTemperature <= 60.0 &&
        newHumidity >= 0.0 &&
        newHumidity <= 100.0) {

      humidity = newHumidity;
      temperature = newTemperature;

      hasValidDht = true;
      dhtFailCount = 0;

      // 최고·최저 온습도 기록 업데이트 (정상 측정값만 반영)
      if (!hasMinMaxRecord) {
        maxTemp = temperature;
        minTemp = temperature;
        maxHumi = humidity;
        minHumi = humidity;
        hasMinMaxRecord = true;
      } else {
        if (temperature > maxTemp) maxTemp = temperature;
        if (temperature < minTemp) minTemp = temperature;
        if (humidity > maxHumi) maxHumi = humidity;
        if (humidity < minHumi) minHumi = humidity;
      }

    } else {

      if (dhtFailCount < 10) {
        dhtFailCount++;
      }
    }
  }

  // LCD 갱신 (200ms마다, 부팅 IP 안내 10초 동안은 IP 화면 유지)
  if (!showBootIp && (currentMillis - lcdUpdateMillis >= 200)) {
  if (currentMillis - lcdUpdateMillis >= 200) {

    lcdUpdateMillis = currentMillis;

    char line0[17];
    char line1[17];

    // 첫 번째 화면: 시간과 날짜 + 요일
    if (screenMode == 0 && timeReady) {

      time_t now = time(nullptr);

      struct tm timeInfo;
      localtime_r(&now, &timeInfo);

      snprintf(
        line0,
        sizeof(line0),
        "%02d:%02d:%02d",
        timeInfo.tm_hour,
        timeInfo.tm_min,
        timeInfo.tm_sec
      );

      snprintf(
        line1,
        sizeof(line1),
        "%04d-%02d-%02d %s",
        timeInfo.tm_year + 1900,
        timeInfo.tm_mon + 1,
        timeInfo.tm_mday,
        WEEKDAYS_SHORT[timeInfo.tm_wday]
      );

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 두 번째 화면: 온도와 습도
    else if (screenMode == 1) {

      if (hasValidDht) {

        snprintf(
          line0,
          sizeof(line0),
          "Temp: %.1f C",
          temperature
        );

        snprintf(
          line1,
          sizeof(line1),
          "Humi: %.1f %%",
          humidity
        );

      } else {

        snprintf(line0, sizeof(line0), "Temp: --.- C");
        snprintf(line1, sizeof(line1), "Humi: --.- %%");
      }

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 세 번째 화면: 요일 상세 표시
    else if (screenMode == 2 && timeReady) {

      time_t now = time(nullptr);

      struct tm timeInfo;
      localtime_r(&now, &timeInfo);

      snprintf(line0, sizeof(line0), "Today is");

      snprintf(
        line1,
        sizeof(line1),
        "%s (%s)",
        WEEKDAYS_FULL[timeInfo.tm_wday],
        WEEKDAYS_SHORT[timeInfo.tm_wday]
      );

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 네 번째 화면: 실내 환경 상태
    else if (screenMode == 3) {

      const char* status = getEnvironmentStatus();

      snprintf(
        line0,
        sizeof(line0),
        "Env: %s",
        status
      );

      if (strcmp(status, "SENSOR ERR") == 0) {

        snprintf(line1, sizeof(line1), "Check DHT11!");

      } else {

        snprintf(
          line1,
          sizeof(line1),
          "%.1fC / %.1f%%",
          temperature,
          humidity
        );
      }

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 다섯 번째 화면: 최고·최저 온도
    else if (screenMode == 4) {
      if (hasMinMaxRecord) {
        snprintf(line0, sizeof(line0), "Temp Max: %.1fC", maxTemp);
        snprintf(line1, sizeof(line1), "Temp Min: %.1fC", minTemp);
      } else {
        snprintf(line0, sizeof(line0), "Temp Max: --.-C");
        snprintf(line1, sizeof(line1), "Temp Min: --.-C");
      }

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 여섯 번째 화면: 최고·최저 습도
    else if (screenMode == 5) {
      if (hasMinMaxRecord) {
        snprintf(line0, sizeof(line0), "Humi Max: %.1f%%", maxHumi);
        snprintf(line1, sizeof(line1), "Humi Min: %.1f%%", minHumi);
      } else {
        snprintf(line0, sizeof(line0), "Humi Max: --.-%%");
        snprintf(line1, sizeof(line1), "Humi Min: --.-%%");
      }

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 일곱 번째 화면: 스톱워치
    else if (screenMode == 6) {
      unsigned long ms = getStopwatchMs();
      unsigned long totalSec = ms / 1000;
      unsigned long min = totalSec / 60;
      unsigned long sec = totalSec % 60;
      unsigned long tenth = (ms % 1000) / 100;

      if (swRunning) {
        snprintf(line0, sizeof(line0), "STOPWATCH  [RUN]");
      } else if (ms > 0) {
        snprintf(line0, sizeof(line0), "STOPWATCH[PAUSE]");
      } else {
        snprintf(line0, sizeof(line0), "STOPWATCH [STOP]");
      }

      snprintf(line1, sizeof(line1), "%02lu:%02lu.%lu", min, sec, tenth);
      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }

    // 여덟 번째 화면: 카운트다운 타이머
    else if (screenMode == 7) {
      if (tmFinished) {
        snprintf(line0, sizeof(line0), "TIMER     [DONE]");
        snprintf(line1, sizeof(line1), "TIME UP!");
      } else {
        unsigned long remMs = getTimerRemainingMs();
        unsigned long totalSec = (remMs + 999) / 1000;
        unsigned long hr = totalSec / 3600;
        unsigned long min = (totalSec % 3600) / 60;
        unsigned long sec = totalSec % 60;

        if (tmRunning) {
          snprintf(line0, sizeof(line0), "TIMER      [RUN]");
        } else if (tmElapsedMs > 0) {
          snprintf(line0, sizeof(line0), "TIMER    [PAUSE]");
        } else {
          snprintf(line0, sizeof(line0), "TIMER     [WAIT]");
        }

        if (hr > 0) {
          snprintf(line1, sizeof(line1), "%02lu:%02lu:%02lu", hr, min, sec);
        } else {
          snprintf(line1, sizeof(line1), "%02lu:%02lu", min, sec);
        }
      }

      printLcdLine(0, line0);
      printLcdLine(1, line1);
    }
  }
 }
}
