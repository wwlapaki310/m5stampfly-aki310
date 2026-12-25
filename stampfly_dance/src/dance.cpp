// Christmas dance mode for StampFly
#include <Arduino.h>
#include <math.h>
#include "dance.hpp"
#include "rc.hpp"
#include "buzzer.h"
#include "led.hpp"
#include "flight_control.hpp"

// flight_control.cpp の変数
extern volatile float Roll_angle_command, Pitch_angle_command;
extern volatile float Yaw_rate_reference;
extern volatile float Alt_ref;

volatile float Dance_alt_offset = 0.0f;

// ---------------- 設定 ----------------
struct DanceProfile {
    float alt_base;   // ダンス中の基準高度 [m]
    float alt_amp;    // 上下の振れ幅 [m]
    float tilt;       // 傾きの大きさ (角度指令。0.05 ≒ 4.5度)
    float yaw_rate;   // ひねりの最大角速度 [rad/s]
    uint32_t color;   // モード表示色
};

static const DanceProfile PROFILES[2] = {
    // せまめ: 35cm, ±4cm, 約4.5度, ひねり約40度
    {0.35f, 0.04f, 0.05f, 1.0f, 0x00ff00},
    // ひろめ: 60cm, ±12cm, 約9度, ひねり約100度
    {0.60f, 0.12f, 0.10f, 2.5f, 0x0000ff},
};

static const float ALT_RAMP_SPEED = 0.15f;  // 基準高度へ向かう速さ [m/s]
static const float PILOT_OVERRIDE = 0.5f;   // これ以上スティックを倒したらダンス停止

// 地上モード (飛ばない): モーターを短く低回転でパルス駆動して「ノる」
static const float DESK_DUTY        = 0.25f;  // 浮かない強さ (机上版で確認済み)
static const float DESK_TWIST_DUTY  = 0.30f;
static const uint32_t DESK_PULSE_MS = 160;
static const uint32_t COUNTDOWN_MS  = 3000;   // モーターが回る前の予告 (ピッ ピッ ピッ)

// ---------------- 曲 ----------------
enum : uint16_t { N_REST = 0, N_C5 = 523, N_D5 = 587, N_E5 = 659, N_F5 = 698, N_G5 = 784 };
struct Note {
    uint16_t freq;
    uint8_t beats;  // 1 = 8分音符
};
static const Note JINGLE[] = {
    {N_E5, 2}, {N_E5, 2}, {N_E5, 4},
    {N_E5, 2}, {N_E5, 2}, {N_E5, 4},
    {N_E5, 2}, {N_G5, 2}, {N_C5, 3}, {N_D5, 1}, {N_E5, 8},
    {N_F5, 2}, {N_F5, 2}, {N_F5, 3}, {N_F5, 1},
    {N_F5, 2}, {N_E5, 2}, {N_E5, 2}, {N_E5, 1}, {N_E5, 1},
    {N_E5, 2}, {N_D5, 2}, {N_D5, 2}, {N_E5, 2}, {N_D5, 4}, {N_G5, 4},
    {N_E5, 2}, {N_E5, 2}, {N_E5, 4},
    {N_E5, 2}, {N_E5, 2}, {N_E5, 4},
    {N_E5, 2}, {N_G5, 2}, {N_C5, 3}, {N_D5, 1}, {N_E5, 8},
    {N_F5, 2}, {N_F5, 2}, {N_F5, 3}, {N_F5, 1},
    {N_F5, 2}, {N_E5, 2}, {N_E5, 2}, {N_E5, 1}, {N_E5, 1},
    {N_G5, 2}, {N_G5, 2}, {N_F5, 2}, {N_D5, 2}, {N_C5, 8},
};
static const int JINGLE_LEN   = sizeof(JINGLE) / sizeof(JINGLE[0]);
static const uint32_t BEAT_MS = 180;  // 飛行用に机上版より少しゆっくり

// ---------------- 振り付け ----------------
enum Move { M_NONE, M_UP, M_LEFT, M_RIGHT, M_FWD, M_BACK, M_TWIST_A, M_TWIST_B };
static const Move CHOREO[] = {M_UP, M_LEFT, M_UP, M_RIGHT, M_UP, M_FWD, M_UP, M_BACK};
static const int CHOREO_LEN = sizeof(CHOREO) / sizeof(CHOREO[0]);

// ---------------- 状態 ----------------
static uint8_t dance_mode   = DANCE_NARROW;
static uint8_t active       = 0;
static int note_idx         = 0;
static int choreo_step      = 0;
static uint32_t note_start  = 0;
static Move cur_move        = M_NONE;
static uint32_t move_dur_ms = 0;
static uint8_t preview      = 0;  // 地上で曲だけ鳴らしている
static uint32_t reject_until = 0;  // 「開始できない」音を止める時刻
static uint8_t desk          = 0;  // 地上モード: 0=停止 1=カウントダウン 2=演奏中
static uint32_t desk_t0      = 0;
static uint8_t desk_pulse_on = 0;  // 今モーターを回している (LEDを白に)

static const int BUZZER_CH = 5;  // buzzer.cpp と同じチャンネル

static void tone_on(uint16_t f) {
    if (f == 0) {
        ledcWriteTone(BUZZER_CH, 0);
        return;
    }
    ledcWriteTone(BUZZER_CH, f);
    ledcWrite(BUZZER_CH, 127);
}
static void tone_off(void) {
    ledcWriteTone(BUZZER_CH, 0);
}

// FLIPボタンの「押した瞬間」を1回だけ返す (押しっぱなしで連続しない)
static uint8_t flip_pressed(void) {
    static int8_t cnt     = 0;
    static uint8_t latched = 0;
    if ((int)Stick[BUTTON_FLIP] == 1) {
        if (cnt < 10) cnt++;
        if (cnt >= 10 && !latched) {
            latched = 1;
            return 1;
        }
    } else {
        if (cnt > 0) cnt--;
        if (cnt == 0) latched = 0;
    }
    return 0;
}

static void start_note(int idx, uint32_t now) {
    const Note &n = JINGLE[idx];
    note_start    = now;
    move_dur_ms   = (uint32_t)n.beats * BEAT_MS;
    if (n.beats >= 8)
        cur_move = (choreo_step++ % 2) ? M_TWIST_B : M_TWIST_A;
    else if (n.beats >= 2)
        cur_move = CHOREO[choreo_step++ % CHOREO_LEN];
    else
        cur_move = M_NONE;
    tone_on(n.freq);
}

// 曲を進める。今の音符の経過時間[ms]を返す。曲が終わったら -1
static int32_t music_step(uint32_t now) {
    const Note &n = JINGLE[note_idx];
    uint32_t dur  = (uint32_t)n.beats * BEAT_MS;
    uint32_t el   = now - note_start;
    if (el >= dur) {
        note_idx++;
        if (note_idx >= JINGLE_LEN) return -1;
        start_note(note_idx, now);
        return 0;
    }
    if (el >= dur * 85 / 100) tone_off();  // 音の切れ目
    return (int32_t)el;
}

void dance_preview_start(void) {
    if (active || desk) return;
    preview     = 1;
    note_idx    = 0;
    choreo_step = 0;
    start_note(0, millis());
}

void dance_stop(void) {
    active           = 0;
    cur_move         = M_NONE;
    Dance_alt_offset = 0.0f;
    tone_off();
}

uint8_t dance_is_active(void) {
    return active;
}

uint32_t dance_led_color(void) {
    if (!active) return PROFILES[dance_mode].color;
    return (note_idx % 2) ? 0xff0000 : 0x00ff00;  // 音ごとに赤/緑
}

static void desk_motors(Move m, float d) {
    float fl = 0, fr = 0, rl = 0, rr = 0;
    switch (m) {
        case M_UP:      fl = fr = rl = rr = d; break;
        case M_LEFT:    fr = rr = d; break;  // 右側を回して左へ傾く
        case M_RIGHT:   fl = rl = d; break;
        case M_FWD:     rl = rr = d; break;  // お尻を上げて前のめり
        case M_BACK:    fl = fr = d; break;
        case M_TWIST_A: fl = rr = d; break;  // 対角ペアの反トルクでひねる
        case M_TWIST_B: fr = rl = d; break;
        default: break;
    }
    set_duty_fl(fl);
    set_duty_fr(fr);
    set_duty_rl(rl);
    set_duty_rr(rr);
    desk_pulse_on = (m != M_NONE && d > 0.0f);
}

static void desk_stop(void) {
    desk          = 0;
    desk_pulse_on = 0;
    cur_move      = M_NONE;
    desk_motors(M_NONE, 0.0f);
    desk_pulse_on = 0;
    tone_off();
}

void dance_desk_start(void) {
    if (active || desk) return;
    preview = 0;
    desk    = 1;
    desk_t0 = millis();
}

uint8_t dance_desk_active(void) {
    return desk;
}

uint32_t dance_desk_color(void) {
    if (desk == 1) return 0xffffff;
    if (desk_pulse_on) return 0xffffff;
    return (note_idx % 2) ? 0xff0000 : 0x00ff00;
}

// 駐機中に毎周期呼ぶ (motor_stop() の後)。
// FLIPボタン: 地上モード (曲＋低回転のモーターパルス) を開始/停止
void dance_parking_update(void) {
    uint32_t now = millis();
    if (active) dance_stop();
    if (reject_until) {
        tone_off();
        reject_until = 0;
    }
    uint8_t flip = flip_pressed();

    if (preview) {
        // 曲だけ再生中 (モーターは回さない)。FLIPで止める
        if (flip || music_step(now) < 0) {
            preview = 0;
            tone_off();
        }
        return;
    }

    if (desk) {
        // 止める条件: FLIP / スティックを倒す / コントローラー切断
        if (flip || rc_isconnected() == 0 || fabsf(Stick[AILERON]) > PILOT_OVERRIDE ||
            fabsf(Stick[ELEVATOR]) > PILOT_OVERRIDE || fabsf(Stick[RUDDER]) > PILOT_OVERRIDE) {
            desk_stop();
            return;
        }
        if (desk == 1) {
            // カウントダウン: 1秒ごとに短いピッ、最後は高い音
            uint32_t el = now - desk_t0;
            if (el >= COUNTDOWN_MS) {
                desk        = 2;
                note_idx    = 0;
                choreo_step = 0;
                start_note(0, now);
            } else if (el % 1000 < 100) {
                tone_on(2000);
            } else {
                tone_off();
            }
            return;
        }
        int32_t el = music_step(now);
        if (el < 0) {  // 曲が終わった
            desk_stop();
            return;
        }
        uint32_t pulse = move_dur_ms * 6 / 10;
        if (pulse > DESK_PULSE_MS) pulse = DESK_PULSE_MS;
        float d = DESK_DUTY;
        if (cur_move == M_TWIST_A || cur_move == M_TWIST_B) {
            pulse = move_dur_ms / 2;
            if (pulse > 300) pulse = 300;
            d = DESK_TWIST_DUTY;
        }
        if ((uint32_t)el < pulse)
            desk_motors(cur_move, d);
        else
            desk_motors(M_NONE, 0.0f);
        return;
    }

    if (flip) dance_desk_start();
}

void dance_flight_update(uint8_t takeoff_done) {
    const DanceProfile &p = PROFILES[dance_mode];
    uint32_t now          = millis();

    if (preview) {  // 地上の試聴が残っていたら止める
        preview = 0;
        tone_off();
    }
    if (desk) {  // 地上モードのまま離陸操作された: 地上モードを止める (モーターは飛行制御が出す)
        desk          = 0;
        desk_pulse_on = 0;
        cur_move      = M_NONE;
        tone_off();
    }
    if (reject_until && (int32_t)(now - reject_until) >= 0) {
        tone_off();
        reject_until = 0;
    }

    // 開始/停止ボタン
    if (flip_pressed()) {
        if (active) {
            dance_stop();
        } else if (takeoff_done) {
            active      = 1;
            note_idx    = 0;
            choreo_step = 0;
            start_note(0, now);
        } else {
            // まだ離陸上昇中: 低い「ブッ」で知らせる (飛行制御を止めないよう非ブロッキング)
            tone_on(300);
            reject_until = now + 250;
        }
    }
    if (!active) {
        Dance_alt_offset = 0.0f;
        return;
    }

    // パイロットがスティックを大きく倒したら即停止
    if (fabsf(Stick[AILERON]) > PILOT_OVERRIDE || fabsf(Stick[ELEVATOR]) > PILOT_OVERRIDE ||
        fabsf(Stick[RUDDER]) > PILOT_OVERRIDE) {
        dance_stop();
        return;
    }

    // 音符の進行。曲が終わったらダンス終了 (ホバリングは継続)
    int32_t el = music_step(now);
    if (el < 0) {
        dance_stop();
        return;
    }

    // 基準高度へゆっくり寄せる
    float d = p.alt_base - Alt_ref;
    float step = ALT_RAMP_SPEED * 0.0025f;
    if (d > step) d = step;
    if (d < -step) d = -step;
    Alt_ref = Alt_ref + d;

    // 動き: どれも「出て戻る」形の正弦波なので、1つの動きで位置がずれにくい
    float t    = (float)el / (float)move_dur_ms;
    float s1   = (t < 1.0f) ? sinf(PI * t) : 0.0f;         // 0→1→0
    float s2   = (t < 1.0f) ? sinf(2.0f * PI * t) : 0.0f;  // 0→1→0→-1→0
    float roll = 0.0f, pitch = 0.0f, yaw = 0.0f, alt = 0.0f;
    switch (cur_move) {
        case M_UP:      alt = p.alt_amp * s1; break;
        case M_LEFT:    roll = -p.tilt * s2; break;
        case M_RIGHT:   roll = p.tilt * s2; break;
        case M_FWD:     pitch = -p.tilt * s2; break;
        case M_BACK:    pitch = p.tilt * s2; break;
        case M_TWIST_A: yaw = p.yaw_rate * s2; break;
        case M_TWIST_B: yaw = -p.yaw_rate * s2; break;
        default: break;
    }
    Roll_angle_command  = Roll_angle_command + roll;
    Pitch_angle_command = Pitch_angle_command + pitch;
    Yaw_rate_reference  = Yaw_rate_reference + yaw;
    Dance_alt_offset    = alt;
}
