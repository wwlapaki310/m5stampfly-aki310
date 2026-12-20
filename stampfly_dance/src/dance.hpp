// Christmas dance mode for StampFly
// ホバリング(高度制御モード)中に、ジングルベルに合わせて
// 上下・左右・前後・ひねりの小さな動きを加える。
#ifndef DANCE_HPP
#define DANCE_HPP

#include <stdint.h>

#define DANCE_NARROW 0  // せまめモード: 低め・小さな動き
#define DANCE_WIDE   1  // ひろめモード: 高め・大きめの動き

// 駐機中に呼ぶ。FLIPボタンで せまめ/ひろめ を切り替える
void dance_parking_update(void);

// 高度制御モードで飛行中、get_command() の最後に呼ぶ。
// FLIPボタンで開始/停止し、ダンス中は姿勢・高度の指令に動きを足す
void dance_flight_update(uint8_t takeoff_done);

// 地上で曲だけ鳴らす (モーターは回さない)。駐機中のみ有効
void dance_preview_start(void);

// ダンスを即停止 (オフセットをゼロに、音を止める)
void dance_stop(void);

uint8_t dance_is_active(void);
uint32_t dance_led_color(void);

// angle_control() で高度目標に足す値 [m]
extern volatile float Dance_alt_offset;

#endif
