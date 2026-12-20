// M5StampFly クリスマスダンス
// ジングルベルのリズムに合わせて、モーターを「浮かない程度」に短くパルス駆動し、
// 机の上で上下(弾む)・左右/前後(傾く)・ひねる 動きをする。飛行はしない。
//
// 安全設計:
//   - 電源ON直後はモーター停止。StampS3のボタン(G0) か シリアル 'g' で開始
//   - 開始前に3秒カウントダウン(ピッピッピッ + LED黄色点滅)
//   - ダンス中はボタン / シリアル 'x' / 任意のキー で即停止
//   - 1曲終わったら自動停止
//   - 出力(duty)は MAX_DUTY_CAP で上限固定。シリアル '+' '-' で調整
//
// シリアルコマンド (115200bps):
//   g: ダンス開始   x: 停止   +/-: 出力を上げる/下げる
//   u/l/r/f/b/t: 単発テスト(上/左/右/前/後/ひねり)   m: 音楽のみ(モーターなし)
//   v: バッテリー電圧を表示

#include <Adafruit_NeoPixel.h>
#include <Wire.h>

// ---- 電圧センサー INA3221 (I2C) ----
constexpr int PIN_SDA = 3, PIN_SCL = 4;
constexpr uint8_t INA3221_ADDR = 0x40;


// ---- StampFly ピン定義 ----
constexpr int PIN_LED_BODY  = 39;  // 機体の WS2812 x2
constexpr int NUM_LED_BODY  = 2;
constexpr int PIN_LED_STAMP = 21;  // StampS3 本体の WS2812
constexpr int PIN_BUZZER    = 40;
constexpr int PIN_BUTTON    = 0;   // StampS3 のボタン (押すとLOW)

constexpr int PIN_FL = 5, PIN_FR = 42, PIN_RL = 10, PIN_RR = 41;
constexpr int MOTOR_PINS[4] = {PIN_FL, PIN_FR, PIN_RL, PIN_RR};
enum { FL = 0, FR = 1, RL = 2, RR = 3 };

// LEDC チャンネルを明示 (タイマーの周波数衝突を避ける)
constexpr int CH_BUZZER = 0;                     // timer0
constexpr int CH_MOTOR[4] = {2, 3, 4, 5};        // timer1, timer2
constexpr uint32_t MOTOR_PWM_FREQ = 150000;
constexpr uint8_t  MOTOR_PWM_RES  = 8;           // 0..255

// ---- 出力設定 (%) ----
constexpr int MAX_DUTY_CAP = 45;   // これ以上は絶対に上げない
int dutyPct = 25;                  // 初期値。浮かない範囲で '+' で少しずつ上げる
constexpr uint16_t PULSE_MAX_MS = 160;

Adafruit_NeoPixel body(NUM_LED_BODY, PIN_LED_BODY, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel stamp(1, PIN_LED_STAMP, NEO_GRB + NEO_KHZ800);
constexpr uint8_t BRIGHTNESS = 60;
uint32_t RED, GREEN, WHITE, GOLD, YELLOW, BLUE;

// ---- 音階 ----
enum : uint16_t {
  N_REST = 0,
  N_C5 = 523, N_D5 = 587, N_E5 = 659, N_F5 = 698, N_G5 = 784,
};
struct Note { uint16_t freq; uint8_t beats; };  // 1 = 8分音符

const Note JINGLE[] = {
  {N_E5,2},{N_E5,2},{N_E5,4},
  {N_E5,2},{N_E5,2},{N_E5,4},
  {N_E5,2},{N_G5,2},{N_C5,3},{N_D5,1},{N_E5,8},
  {N_F5,2},{N_F5,2},{N_F5,3},{N_F5,1},
  {N_F5,2},{N_E5,2},{N_E5,2},{N_E5,1},{N_E5,1},
  {N_E5,2},{N_D5,2},{N_D5,2},{N_E5,2},{N_D5,4},{N_G5,4},
  {N_E5,2},{N_E5,2},{N_E5,4},
  {N_E5,2},{N_E5,2},{N_E5,4},
  {N_E5,2},{N_G5,2},{N_C5,3},{N_D5,1},{N_E5,8},
  {N_F5,2},{N_F5,2},{N_F5,3},{N_F5,1},
  {N_F5,2},{N_E5,2},{N_E5,2},{N_E5,1},{N_E5,1},
  {N_G5,2},{N_G5,2},{N_F5,2},{N_D5,2},{N_C5,8},
};
constexpr int JINGLE_LEN = sizeof(JINGLE) / sizeof(JINGLE[0]);
constexpr uint16_t BEAT_MS = 120;

// ---- 動き ----
enum Move { M_NONE, M_UP, M_LEFT, M_RIGHT, M_FWD, M_BACK, M_TWIST_A, M_TWIST_B };
const char *MOVE_NAME[] = {"none", "up", "left", "right", "fwd", "back", "twistA", "twistB"};

// 小節ごとの振り付けパターン (4分音符以上の音で順に進む)
const Move CHOREO[] = {M_UP, M_LEFT, M_UP, M_RIGHT, M_UP, M_FWD, M_UP, M_BACK};
constexpr int CHOREO_LEN = sizeof(CHOREO) / sizeof(CHOREO[0]);

volatile bool abortReq = false;

// ================= モーター =================
void motorsWrite(const int pct[4]) {
  for (int i = 0; i < 4; ++i) {
    int p = constrain(pct[i], 0, MAX_DUTY_CAP);
    ledcWrite(MOTOR_PINS[i], (uint32_t)p * 255 / 100);
  }
}
void motorsOff() {
  for (int i = 0; i < 4; ++i) ledcWrite(MOTOR_PINS[i], 0);
}

// 動きに応じて各モーターの出力を決める
// 左に傾く = 右側を持ち上げる = 右モーターを回す、など
void motorsForMove(Move m, int d) {
  int p[4] = {0, 0, 0, 0};
  switch (m) {
    case M_UP:      p[FL] = p[FR] = p[RL] = p[RR] = d; break;
    case M_LEFT:    p[FR] = p[RR] = d; break;
    case M_RIGHT:   p[FL] = p[RL] = d; break;
    case M_FWD:     p[RL] = p[RR] = d; break;   // お尻を上げて前のめり
    case M_BACK:    p[FL] = p[FR] = d; break;
    case M_TWIST_A: p[FL] = p[RR] = d; break;   // 対角ペアの反トルクでひねる
    case M_TWIST_B: p[FR] = p[RL] = d; break;
    default: break;
  }
  motorsWrite(p);
}

// ================= LED / ブザー =================
void setAll(uint32_t a, uint32_t b, uint32_t s) {
  body.setPixelColor(0, a); body.setPixelColor(1, b); stamp.setPixelColor(0, s);
  body.show(); stamp.show();
}
void toneOn(uint16_t f) { if (f) ledcWriteTone(PIN_BUZZER, f); else ledcWrite(PIN_BUZZER, 0); }
void toneOff()          { ledcWrite(PIN_BUZZER, 0); }

void lightForMove(int idx, uint16_t freq, Move m) {
  bool flip = idx % 2;
  uint32_t c1 = flip ? RED : GREEN, c2 = flip ? GREEN : RED;
  // 機体LEDは上下に並んでいて左右の区別がないので、動く拍で両方を白くフラッシュ
  if (m != M_NONE) c1 = c2 = WHITE;
  setAll(c1, c2, freq >= N_G5 ? WHITE : GOLD);
}

// ================= 停止判定付き待機 =================
bool buttonPressed() { return digitalRead(PIN_BUTTON) == LOW; }

void pollAbort() {
  if (buttonPressed()) abortReq = true;
  while (Serial.available()) { Serial.read(); abortReq = true; }  // 何か届いたら止める
}

// ms 待つ。途中で停止要求があれば false
bool waitMs(uint32_t ms) {
  uint32_t end = millis() + ms;
  while ((int32_t)(end - millis()) > 0) {
    pollAbort();
    if (abortReq) { motorsOff(); toneOff(); return false; }
    delay(2);
  }
  return true;
}

void waitButtonRelease() {
  while (buttonPressed()) delay(10);
  delay(50);
}

// ================= ダンス本体 =================
bool countdown() {
  Serial.println("3秒後にモーターが回ります。止めるにはボタン / 任意キー");
  for (int i = 0; i < 3; ++i) {
    setAll(YELLOW, YELLOW, YELLOW);
    toneOn(1500);
    if (!waitMs(150)) return false;
    toneOff();
    setAll(0, 0, 0);
    if (!waitMs(850)) return false;
  }
  return true;
}

void dance(bool withMotors) {
  abortReq = false;
  waitButtonRelease();
  while (Serial.available()) Serial.read();
  if (withMotors && !countdown()) { Serial.println("中止"); setAll(0, 0, 0); return; }

  Serial.printf("ダンス開始 (duty %d%%, motors %s)\n", dutyPct, withMotors ? "ON" : "OFF");
  int step = 0;
  for (int i = 0; i < JINGLE_LEN; ++i) {
    const Note &n = JINGLE[i];
    uint32_t dur = (uint32_t)n.beats * BEAT_MS;

    // 振り付け: 長い音はひねる、4分音符以上はパターン通り、短い音は動かない
    Move m = M_NONE;
    if (n.beats >= 8)      m = (step++ % 2) ? M_TWIST_B : M_TWIST_A;
    else if (n.beats >= 2) m = CHOREO[step++ % CHOREO_LEN];

    // 長い音の「ひねり」は少しだけ長く・強く
    uint32_t pulse = min<uint32_t>(dur * 6 / 10, PULSE_MAX_MS);
    int d = dutyPct;
    if (m == M_TWIST_A || m == M_TWIST_B) { pulse = min<uint32_t>(dur / 2, 300); d = dutyPct + 5; }

    lightForMove(i, n.freq, m);
    toneOn(n.freq);
    if (withMotors && m != M_NONE) motorsForMove(m, d);

    uint32_t toneMs = dur * 85 / 100;
    if (m != M_NONE && pulse < toneMs) {
      if (!waitMs(pulse)) break;
      motorsOff();
      if (!waitMs(toneMs - pulse)) break;
    } else {
      if (!waitMs(toneMs)) break;
      motorsOff();
    }
    toneOff();
    if (!waitMs(dur - toneMs)) break;
  }
  motorsOff();
  toneOff();
  setAll(0, 0, 0);
  waitButtonRelease();
  Serial.println(abortReq ? "停止しました" : "ダンス終了");
  abortReq = false;
}

void testMove(Move m) {
  Serial.printf("テスト: %s (duty %d%%)\n", MOVE_NAME[m], dutyPct);
  abortReq = false;
  setAll(WHITE, WHITE, BLUE);
  motorsForMove(m, dutyPct);
  waitMs(PULSE_MAX_MS);
  motorsOff();
  setAll(0, 0, 0);
}

// 各チャンネルのバス電圧を表示 (レジスタ 0x02/0x04/0x06, LSB 8mV)
void printVoltage() {
  bool any = false;
  for (int ch = 0; ch < 3; ++ch) {
    Wire.beginTransmission(INA3221_ADDR);
    Wire.write(0x02 + ch * 2);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(INA3221_ADDR, (uint8_t)2) != 2) {
      Serial.println("INA3221 が応答しません");
      return;
    }
    int16_t raw = (Wire.read() << 8) | Wire.read();
    float v = (raw >> 3) * 0.008f;
    Serial.printf("CH%d: %.2f V\n", ch + 1, v);
    any = true;
  }
  if (any) Serial.println("(3.3V以上ならバッテリーあり / 0V付近ならバッテリーなし)");
}

// ================= setup / loop =================
void setup() {
  // まずモーターピンを LOW に
  for (int p : MOTOR_PINS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }
  for (int i = 0; i < 4; ++i) {
    ledcAttachChannel(MOTOR_PINS[i], MOTOR_PWM_FREQ, MOTOR_PWM_RES, CH_MOTOR[i]);
    ledcWrite(MOTOR_PINS[i], 0);
  }
  ledcAttachChannel(PIN_BUZZER, 2000, 10, CH_BUZZER);
  toneOff();

  pinMode(PIN_BUTTON, INPUT_PULLUP);
  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.begin(115200);

  body.begin();  body.setBrightness(BRIGHTNESS);
  stamp.begin(); stamp.setBrightness(BRIGHTNESS);
  RED = body.Color(255, 0, 0);   GREEN = body.Color(0, 255, 0);
  WHITE = body.Color(255, 255, 255); GOLD = body.Color(255, 140, 0);
  YELLOW = body.Color(255, 200, 0);  BLUE = body.Color(0, 0, 255);

  delay(500);
  Serial.println("StampFly Christmas Dance - ボタン or 'g' で開始, 'm' で音楽のみ");
}

uint32_t lastIdleBlink = 0;

void loop() {
  // 待機中: 緑をゆっくり点滅
  if (millis() - lastIdleBlink > 1000) {
    lastIdleBlink = millis();
    static bool on = false; on = !on;
    setAll(0, 0, on ? GREEN : 0);
  }

  if (buttonPressed()) { dance(true); return; }

  if (Serial.available()) {
    char c = Serial.read();
    switch (c) {
      case 'g': dance(true); break;
      case 'm': dance(false); break;
      case '+': dutyPct = min(dutyPct + 5, MAX_DUTY_CAP); Serial.printf("duty %d%%\n", dutyPct); break;
      case '-': dutyPct = max(dutyPct - 5, 0);            Serial.printf("duty %d%%\n", dutyPct); break;
      case 'u': testMove(M_UP); break;
      case 'l': testMove(M_LEFT); break;
      case 'r': testMove(M_RIGHT); break;
      case 'f': testMove(M_FWD); break;
      case 'b': testMove(M_BACK); break;
      case 't': testMove(M_TWIST_A); break;
      case 'x': motorsOff(); break;
      case 'v': printVoltage(); break;
      default: break;
    }
  }
}
