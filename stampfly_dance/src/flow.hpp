// オプティカルフローセンサー PMW3901MB (StampFly 機体裏, SPI CS=G12)
// BMI270 と同じ SPI2 バスに 2台目のデバイスとして追加する。
#ifndef FLOW_HPP
#define FLOW_HPP

#include <stdint.h>

// imu_init() (SPIバス初期化) の後に呼ぶ。成功で 1
uint8_t flow_init(void);
uint8_t flow_is_ok(void);

// 前回からの移動量 (センサーのカウント) を読む。成功で 1
uint8_t flow_read_motion(int16_t *dx, int16_t *dy);

// 表面品質 (SQUAL)。模様が少ないと小さくなる
uint8_t flow_read_squal(void);

// loop_400Hz から毎周期呼ぶ (内部で 100Hz に間引いて速度を推定)
void flow_update(void);
// 15秒間、速度の推定値を表示する ('v' コマンド)
void flow_velocity_stream_start(void);

extern volatile float Flow_vel_right, Flow_vel_fwd;  // [m/s]
extern volatile float Flow_pos_right, Flow_pos_fwd;  // [m]
extern volatile uint8_t Flow_squal;
extern float Flow_rad_per_count, Flow_gyro_sign_x, Flow_gyro_sign_y;

// 駐機中に毎周期呼ぶ: 'o' コマンドの表示を行う
void flow_parking_update(void);
// 診断用: レジスタを表示
void flow_dump(void);
// 10秒間、移動量を表示する
void flow_stream_start(void);

#endif
