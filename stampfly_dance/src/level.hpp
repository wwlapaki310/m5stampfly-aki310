// 水平キャリブレーション
// 水平な場所に置いた状態で姿勢の読みを平均し、その値を「水平」として保存する。
// 姿勢センサーの個体差で機体が少し傾いて飛び、横に流れるのを減らす。
#ifndef LEVEL_HPP
#define LEVEL_HPP

// 起動時に呼ぶ: 保存済みの補正値を読み込む
void level_init(void);

// 駐機中に毎周期呼ぶ: USBシリアルのコマンドを処理する
//   a: 今の傾き(度)と補正値を表示
//   c: 水平キャリブレーション (2秒間平均して保存)
//   z: 補正値を消す
//   R/L/F/B: 右/左/奥/手前 へ 0.5度ずつ傾ける補正を足す (USB口を手前にして上から見た向き)
//   m: 曲だけ鳴らす (モーターなし)
void level_parking_update(void);

// 補正値 [rad]。角度制御で「水平」の基準に使う
extern volatile float Level_trim_roll, Level_trim_pitch;

#endif
