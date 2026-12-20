// M5StampFly クリスマス演出: LED + ブザーでジングルベル
// プロペラ(モーター)は回しません。

#include <Adafruit_NeoPixel.h>

// ---- StampFly ピン定義 ----
constexpr int PIN_LED_BODY   = 39;  // 機体の WS2812 x2
constexpr int NUM_LED_BODY   = 2;
constexpr int PIN_LED_STAMP  = 21;  // StampS3 本体の WS2812 x1
constexpr int PIN_BUZZER     = 40;
constexpr int MOTOR_PINS[]   = {5, 10, 41, 42};

Adafruit_NeoPixel body(NUM_LED_BODY, PIN_LED_BODY, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel stamp(1, PIN_LED_STAMP, NEO_GRB + NEO_KHZ800);

constexpr uint8_t BRIGHTNESS = 60;

// ---- 音階 (Hz) ----
enum : uint16_t {
  N_REST = 0,
  N_C5 = 523, N_D5 = 587, N_E5 = 659, N_F5 = 698, N_G5 = 784, N_A5 = 880, N_B5 = 988, N_C6 = 1047,
};

struct Note { uint16_t freq; uint16_t beats; };  // beats: 1 = 8分音符

// ジングルベル (サビ)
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
constexpr uint16_t BEAT_MS = 120;  // 8分音符の長さ

// ---- 色 ----
uint32_t RED, GREEN, WHITE, GOLD;

void setAll(uint32_t a, uint32_t b, uint32_t s) {
  body.setPixelColor(0, a);
  body.setPixelColor(1, b);
  stamp.setPixelColor(0, s);
  body.show();
  stamp.show();
}

// 音符ごとに赤/緑を入れ替え、高い音ほど白っぽく光らせる
void lightForNote(int idx, uint16_t freq) {
  if (freq == N_REST) { setAll(0, 0, 0); return; }
  bool flip = idx % 2;
  uint32_t c1 = flip ? RED : GREEN;
  uint32_t c2 = flip ? GREEN : RED;
  uint32_t s  = (freq >= N_G5) ? WHITE : GOLD;
  setAll(c1, c2, s);
}

void toneOn(uint16_t f)  { if (f) ledcWriteTone(PIN_BUZZER, f); else ledcWrite(PIN_BUZZER, 0); }
void toneOff()           { ledcWrite(PIN_BUZZER, 0); }

void playJingleBells() {
  for (int i = 0; i < JINGLE_LEN; ++i) {
    const Note &n = JINGLE[i];
    uint32_t dur = (uint32_t)n.beats * BEAT_MS;
    lightForNote(i, n.freq);
    toneOn(n.freq);
    delay(dur * 85 / 100);
    toneOff();
    body.setBrightness(BRIGHTNESS / 4); body.show();  // 音の切れ目で少し暗く
    delay(dur * 15 / 100);
    body.setBrightness(BRIGHTNESS);
  }
  toneOff();
}

// 曲の合間: キラキラ(ランダムに白く瞬く)ツリーライト
void twinkle(uint32_t ms) {
  uint32_t end = millis() + ms;
  while ((int32_t)(end - millis()) > 0) {
    for (int i = 0; i < NUM_LED_BODY; ++i) {
      uint32_t base = (i == 0) ? RED : GREEN;
      body.setPixelColor(i, random(10) == 0 ? WHITE : base);
    }
    body.show();
    stamp.setPixelColor(0, random(3) == 0 ? WHITE : GOLD);
    stamp.show();
    delay(90);
  }
}

void setup() {
  // 安全のためモーター出力を LOW に固定
  for (int p : MOTOR_PINS) { pinMode(p, OUTPUT); digitalWrite(p, LOW); }

  Serial.begin(115200);
  body.begin();  body.setBrightness(BRIGHTNESS);
  stamp.begin(); stamp.setBrightness(BRIGHTNESS);

  RED   = body.Color(255, 0, 0);
  GREEN = body.Color(0, 255, 0);
  WHITE = body.Color(255, 255, 255);
  GOLD  = body.Color(255, 140, 0);

  ledcAttach(PIN_BUZZER, 2000, 10);
  toneOff();
  randomSeed(esp_random());
  Serial.println("Merry Christmas from StampFly!");
}

void loop() {
  playJingleBells();
  twinkle(6000);
}
