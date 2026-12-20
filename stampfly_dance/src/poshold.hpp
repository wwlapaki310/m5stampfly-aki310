// 位置保持 (オプティカルフロー + 下向き距離センサー)
// 高度維持モードでホバリング中、横の速度と位置のずれを 0 にするよう
// ロール/ピッチの角度指令に補正を足す。
#ifndef POSHOLD_HPP
#define POSHOLD_HPP

#include <stdint.h>

void poshold_init(void);  // 保存済みのゲイン倍率と有効/無効を読み込む

// get_command() の中、ダンスより前に呼ぶ。
// active_ok: 高度維持モード かつ 離陸上昇が終わっている かつ アングルモード
void poshold_update(uint8_t active_ok);

void poshold_reset(void);

uint8_t poshold_is_engaged(void);  // 今まさに補正を出しているか (LED表示用)

// 駐機中の USB コマンド
//   h: 位置保持 ON/OFF   [ : ゲイン ×0.8   ] : ゲイン ×1.25   i: 状態表示
void poshold_command(char c);

#endif
