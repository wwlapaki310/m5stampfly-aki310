// 水平キャリブレーション
#include <Arduino.h>
#include <Preferences.h>
#include "level.hpp"
#include "sensor.hpp"
#include "buzzer.h"
#include "dance.hpp"
#include "flow.hpp"
#include "poshold.hpp"

volatile float Level_trim_roll = 0.0f, Level_trim_pitch = 0.0f;

static const int CALIB_SAMPLES = 800;  // 400Hz で 2秒
static int calib_count         = -1;   // -1: キャリブレーションしていない
static double sum_roll = 0.0, sum_pitch = 0.0;

static void save_trim(void) {
    Preferences pref;
    pref.begin("level", false);
    pref.putFloat("roll", Level_trim_roll);
    pref.putFloat("pitch", Level_trim_pitch);
    pref.end();
}

void level_init(void) {
    Preferences pref;
    pref.begin("level", true);
    Level_trim_roll  = pref.getFloat("roll", 0.0f);
    Level_trim_pitch = pref.getFloat("pitch", 0.0f);
    pref.end();
    USBSerial.printf("Level trim: roll %.2f deg, pitch %.2f deg\r\n", Level_trim_roll * RAD_TO_DEG,
                     Level_trim_pitch * RAD_TO_DEG);
}

static void print_angles(void) {
    USBSerial.printf("angle: roll %.2f deg, pitch %.2f deg | trim: roll %.2f, pitch %.2f | corrected: roll %.2f, pitch %.2f\r\n",
                     Roll_angle * RAD_TO_DEG, Pitch_angle * RAD_TO_DEG, Level_trim_roll * RAD_TO_DEG,
                     Level_trim_pitch * RAD_TO_DEG, (Roll_angle - Level_trim_roll) * RAD_TO_DEG,
                     (Pitch_angle - Level_trim_pitch) * RAD_TO_DEG);
}

void level_parking_update(void) {
    // キャリブレーション中: サンプルを貯める
    if (calib_count >= 0) {
        sum_roll += Roll_angle;
        sum_pitch += Pitch_angle;
        calib_count++;
        if (calib_count >= CALIB_SAMPLES) {
            float r = sum_roll / CALIB_SAMPLES;
            float p = sum_pitch / CALIB_SAMPLES;
            calib_count = -1;
            // 10度以上ずれていたら置き方がおかしいので保存しない
            if (fabsf(r) > 10.0f * DEG_TO_RAD || fabsf(p) > 10.0f * DEG_TO_RAD) {
                USBSerial.printf("NG: tilt too large (roll %.2f, pitch %.2f deg). Put it on a level surface.\r\n",
                                 r * RAD_TO_DEG, p * RAD_TO_DEG);
                buzzer_sound(1000, 300);
                return;
            }
            Level_trim_roll  = r;
            Level_trim_pitch = p;
            save_trim();
            USBSerial.printf("Saved level trim: roll %.2f deg, pitch %.2f deg\r\n", r * RAD_TO_DEG, p * RAD_TO_DEG);
            buzzer_sound(3000, 80);
            delay(60);
            buzzer_sound(4000, 80);
        }
        return;
    }

    while (USBSerial.available()) {
        char c = USBSerial.read();
        if (c == 'a') {
            print_angles();
        } else if (c == 'c') {
            USBSerial.println("Calibrating level... keep it still (2s)");
            sum_roll = sum_pitch = 0.0;
            calib_count          = 0;
            return;
        } else if (c == 'R' || c == 'L' || c == 'F' || c == 'B') {
            // 流れ方を見て補正を少しずつ足す (USB口を手前にして上から見た向き)
            //   R: 右へ傾ける (右に流れる量を増やす = 左への流れを打ち消す)
            //   L: 左へ  F: 奥(USBの反対側)へ  B: 手前(USB側)へ
            // 実機確認: 右側を持ち上げると roll が負、奥側を持ち上げると pitch が正
            //   → 右へ傾ける = roll を正へ、奥へ傾ける = pitch を負へ
            const float step = 0.5f * DEG_TO_RAD;
            if (c == 'R') Level_trim_roll += step;
            if (c == 'L') Level_trim_roll -= step;
            if (c == 'F') Level_trim_pitch -= step;
            if (c == 'B') Level_trim_pitch += step;
            save_trim();
            USBSerial.printf("Trim %c: roll %.2f deg, pitch %.2f deg (saved)\r\n", c, Level_trim_roll * RAD_TO_DEG,
                             Level_trim_pitch * RAD_TO_DEG);
        } else if (c == 'p') {
            flow_dump();
        } else if (c == 'h' || c == '[' || c == ']' || c == 'i') {
            poshold_command(c);
        } else if (c == 'v') {
            flow_velocity_stream_start();
        } else if (c == 'o') {
            flow_stream_start();
        } else if (c == 'm') {
            USBSerial.println("Playing song (motors off). FLIP button to stop");
            dance_preview_start();
        } else if (c == 'd') {
            USBSerial.println("Ground dance: motors start in 3 s! FLIP or any key... (FLIP to stop)");
            dance_desk_start();
        } else if (c == 'z') {
            Level_trim_roll = Level_trim_pitch = 0.0f;
            save_trim();
            USBSerial.println("Level trim cleared");
        }
    }
}
