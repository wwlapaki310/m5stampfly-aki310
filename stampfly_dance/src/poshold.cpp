// 位置保持 (オプティカルフロー + 下向き距離センサー)
#include <Arduino.h>
#include <Preferences.h>
#include "poshold.hpp"
#include "flow.hpp"
#include "rc.hpp"
#include "sensor.hpp"

extern volatile float Roll_angle_command, Pitch_angle_command;

// ---------------- 設定 ----------------
// 基本ゲイン (gain_scale 倍して使う)
static const float KP_POS   = 0.8f;   // 位置ずれ [m] → 目標速度 [m/s]
static const float KP_VEL   = 0.10f;  // 速度誤差 [m/s] → 傾き [rad]  (0.1 rad ≒ 5.7度 / 1m/s)
static const float KI_VEL   = 0.03f;  // 速度誤差の積分 → 傾き [rad]
static const float VEL_MAX  = 0.3f;   // 位置を戻すときの最大速度 [m/s]
static const float TILT_MAX = 5.0f * DEG_TO_RAD;  // 位置保持が出す最大の傾き
static const float TILT_INT_MAX  = 3.0f * DEG_TO_RAD;  // 積分ぶんの上限

static const float STICK_DEADBAND = 0.10f;  // これ以上倒すとパイロット優先
static const uint8_t SQUAL_MIN    = 30;     // 床の模様が見えているか
static const int16_t RANGE_MIN_MM = 80;     // フローセンサーのピントが合う最短距離
static const int16_t RANGE_MAX_MM = 1500;

static const float DT = 0.0025f;  // 400Hz

// ---------------- 状態 ----------------
static uint8_t enabled    = 1;
static float gain_scale   = 1.0f;
static uint8_t engaged    = 0;
static float target_right = 0.0f, target_fwd = 0.0f;
static float int_right = 0.0f, int_fwd = 0.0f;
static float out_right = 0.0f, out_fwd = 0.0f;  // 出している傾き [rad] (表示用)

static void save(void) {
    Preferences p;
    p.begin("poshold", false);
    p.putUChar("en", enabled);
    p.putFloat("gain", gain_scale);
    p.end();
}

void poshold_init(void) {
    Preferences p;
    p.begin("poshold", true);
    enabled    = p.getUChar("en", 1);
    gain_scale = p.getFloat("gain", 1.0f);
    p.end();
    USBSerial.printf("PosHold: %s, gain x%.2f\r\n", enabled ? "ON" : "OFF", gain_scale);
}

void poshold_reset(void) {
    engaged      = 0;
    target_right = Flow_pos_right;
    target_fwd   = Flow_pos_fwd;
    int_right = int_fwd = 0.0f;
    out_right = out_fwd = 0.0f;
}

uint8_t poshold_is_engaged(void) {
    return engaged;
}

static float clampf(float v, float lim) {
    if (v > lim) return lim;
    if (v < -lim) return -lim;
    return v;
}

void poshold_update(uint8_t active_ok) {
    // 使える条件
    uint8_t sensor_ok = flow_is_ok() && Flow_squal >= SQUAL_MIN && Range >= RANGE_MIN_MM && Range <= RANGE_MAX_MM;
    uint8_t pilot =
        fabsf(Stick[AILERON]) > STICK_DEADBAND || fabsf(Stick[ELEVATOR]) > STICK_DEADBAND;

    if (!enabled || !active_ok || !sensor_ok || pilot) {
        // パイロットが操縦中/条件外: 補正を出さず、離した場所を新しい目標にする
        poshold_reset();
        return;
    }
    engaged = 1;

    const float g = gain_scale;

    // 位置ずれ → 目標速度
    float vcmd_r = clampf(KP_POS * (target_right - Flow_pos_right), VEL_MAX);
    float vcmd_f = clampf(KP_POS * (target_fwd - Flow_pos_fwd), VEL_MAX);

    // 速度誤差 → 傾き
    float ev_r = vcmd_r - Flow_vel_right;
    float ev_f = vcmd_f - Flow_vel_fwd;
    int_right  = clampf(int_right + g * KI_VEL * ev_r * DT, TILT_INT_MAX);
    int_fwd    = clampf(int_fwd + g * KI_VEL * ev_f * DT, TILT_INT_MAX);
    out_right  = clampf(g * KP_VEL * ev_r + int_right, TILT_MAX);  // 右へ加速したい傾き
    out_fwd    = clampf(g * KP_VEL * ev_f + int_fwd, TILT_MAX);    // 奥へ加速したい傾き

    // 角度指令へ (Roll_angle_reference = 0.5π × command)
    // 実機確認: 右側が下がる = roll 正 → 右へ加速。奥側が上がる = pitch 正 → 手前へ加速
    Roll_angle_command  = Roll_angle_command + out_right / (0.5f * PI);
    Pitch_angle_command = Pitch_angle_command - out_fwd / (0.5f * PI);
}

void poshold_command(char c) {
    if (c == 'h') {
        enabled = !enabled;
        save();
    } else if (c == '[') {
        gain_scale *= 0.8f;
        save();
    } else if (c == ']') {
        gain_scale *= 1.25f;
        if (gain_scale > 4.0f) gain_scale = 4.0f;
        save();
    }
    USBSerial.printf("PosHold: %s, gain x%.2f | squal %u range %d mm | v_right %.3f v_fwd %.3f m/s\r\n",
                     enabled ? "ON" : "OFF", gain_scale, Flow_squal, Range, Flow_vel_right, Flow_vel_fwd);
}
