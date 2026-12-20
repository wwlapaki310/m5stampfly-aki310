// オプティカルフローセンサー PMW3901MB ドライバ (ESP-IDF SPI)
// レジスタ設定値は Bitcraze_PMW3901 (MIT License, Copyright (c) 2017 Bitcraze AB) より
#include <Arduino.h>
#include <driver/spi_master.h>
#include "flow.hpp"

static const int PIN_FLOW_CS = 12;
static spi_device_handle_t flow_dev = NULL;
static uint8_t flow_ok              = 0;

static uint8_t xfer(uint8_t out);

// BMI270 (SPI mode 0, クロック待機 LOW) と同じバスなので、そのまま CS を下げると
// mode 3 (待機 HIGH) への切り替わりで余計なクロックが入り、データがずれる。
// CS を下げる前に CS HIGH のまま空の転送を1回して、クロックを HIGH 待機にしておく。
static void cs_low(void) {
    xfer(0x00);
    digitalWrite(PIN_FLOW_CS, LOW);
}
static void cs_high(void) {
    digitalWrite(PIN_FLOW_CS, HIGH);
}

static uint8_t xfer(uint8_t out) {
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.flags      = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
    t.length     = 8;
    t.tx_data[0] = out;
    spi_device_polling_transmit(flow_dev, &t);
    return t.rx_data[0];
}

static void reg_write(uint8_t reg, uint8_t value) {
    cs_low();
    delayMicroseconds(50);
    xfer(reg | 0x80);
    xfer(value);
    delayMicroseconds(50);
    cs_high();
    delayMicroseconds(200);
}

static uint8_t reg_read(uint8_t reg) {
    cs_low();
    delayMicroseconds(50);
    xfer(reg & 0x7f);
    delayMicroseconds(50);
    uint8_t v = xfer(0);
    delayMicroseconds(100);
    cs_high();
    return v;
}

static void init_registers(void) {
    static const uint8_t T1[][2] = {
        {0x7F, 0x00}, {0x61, 0xAD}, {0x7F, 0x03}, {0x40, 0x00}, {0x7F, 0x05}, {0x41, 0xB3}, {0x43, 0xF1},
        {0x45, 0x14}, {0x5B, 0x32}, {0x5F, 0x34}, {0x7B, 0x08}, {0x7F, 0x06}, {0x44, 0x1B}, {0x40, 0xBF},
        {0x4E, 0x3F}, {0x7F, 0x08}, {0x65, 0x20}, {0x6A, 0x18}, {0x7F, 0x09}, {0x4F, 0xAF}, {0x5F, 0x40},
        {0x48, 0x80}, {0x49, 0x80}, {0x57, 0x77}, {0x60, 0x78}, {0x61, 0x78}, {0x62, 0x08}, {0x63, 0x50},
        {0x7F, 0x0A}, {0x45, 0x60}, {0x7F, 0x00}, {0x4D, 0x11}, {0x55, 0x80}, {0x74, 0x1F}, {0x75, 0x1F},
        {0x4A, 0x78}, {0x4B, 0x78}, {0x44, 0x08}, {0x45, 0x50}, {0x64, 0xFF}, {0x65, 0x1F}, {0x7F, 0x14},
        {0x65, 0x60}, {0x66, 0x08}, {0x63, 0x78}, {0x7F, 0x15}, {0x48, 0x58}, {0x7F, 0x07}, {0x41, 0x0D},
        {0x43, 0x14}, {0x4B, 0x0E}, {0x45, 0x0F}, {0x44, 0x42}, {0x4C, 0x80}, {0x7F, 0x10}, {0x5B, 0x02},
        {0x7F, 0x07}, {0x40, 0x41}, {0x70, 0x00},
    };
    static const uint8_t T2[][2] = {
        {0x32, 0x44}, {0x7F, 0x07}, {0x40, 0x40}, {0x7F, 0x06}, {0x62, 0xf0}, {0x63, 0x00}, {0x7F, 0x0D},
        {0x48, 0xC0}, {0x6F, 0xd5}, {0x7F, 0x00}, {0x5B, 0xa0}, {0x4E, 0xA8}, {0x5A, 0x50}, {0x40, 0x80},
    };
    for (auto &r : T1) reg_write(r[0], r[1]);
    delay(100);
    for (auto &r : T2) reg_write(r[0], r[1]);
}

uint8_t flow_init(void) {
    pinMode(PIN_FLOW_CS, OUTPUT);
    cs_high();

    spi_device_interface_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.mode           = 3;
    cfg.clock_speed_hz = 2 * 1000 * 1000;
    cfg.spics_io_num   = -1;  // CS は手動で制御 (バイト間の待ち時間が必要なため)
    cfg.queue_size     = 1;
    if (spi_bus_add_device(SPI2_HOST, &cfg, &flow_dev) != ESP_OK) {
        USBSerial.printf("Flow: spi_bus_add_device failed\r\n");
        return 0;
    }

    // SPI リセット
    cs_low();
    delay(1);
    cs_high();
    delay(1);

    reg_write(0x3A, 0x5A);  // power on reset
    delay(5);
    uint8_t id  = reg_read(0x00);
    uint8_t inv = reg_read(0x5F);
    USBSerial.printf("Flow: product ID 0x%02X (expect 0x49), inverse 0x%02X (expect 0xB6)\r\n", id, inv);
    if (id != 0x49 || inv != 0xB6) {
        USBSerial.printf("Flow: NOT FOUND\r\n");
        return 0;
    }
    for (uint8_t r = 0x02; r <= 0x06; r++) reg_read(r);
    delay(1);
    init_registers();
    flow_ok = 1;
    USBSerial.printf("Flow: OK\r\n");
    return 1;
}

uint8_t flow_is_ok(void) {
    return flow_ok;
}

// モーションバースト読み出し (0x16): 1回のCSで12バイト。個別読み出しより速い
struct __attribute__((packed)) MotionBurst {
    uint8_t motion;
    uint8_t observation;
    int16_t dx;
    int16_t dy;
    uint8_t squal;
    uint8_t raw_sum;
    uint8_t raw_max;
    uint8_t raw_min;
    uint8_t shutter_hi;
    uint8_t shutter_lo;
};

static uint8_t read_burst(MotionBurst *mb) {
    if (!flow_ok) return 0;
    cs_low();
    delayMicroseconds(50);
    xfer(0x16);
    delayMicroseconds(50);
    spi_transaction_t t;
    uint8_t tx[12] = {0}, rx[12] = {0};
    memset(&t, 0, sizeof(t));
    t.length    = 8 * sizeof(rx);
    t.tx_buffer = tx;
    t.rx_buffer = rx;
    spi_device_polling_transmit(flow_dev, &t);
    delayMicroseconds(50);
    cs_high();
    memcpy(mb, rx, sizeof(*mb));
    return 1;
}

uint8_t flow_read_motion(int16_t *dx, int16_t *dy) {
    MotionBurst mb;
    if (!read_burst(&mb)) return 0;
    *dx = mb.dx;
    *dy = mb.dy;
    return 1;
}

uint8_t flow_read_squal(void) {
    if (!flow_ok) return 0;
    return reg_read(0x07);
}

// 診断: 主要レジスタをそのまま表示
void flow_dump(void) {
    for (int i = 0; i < 5; i++) {
        MotionBurst mb;
        read_burst(&mb);
        USBSerial.printf("id %02X motion %02X dx %d dy %d squal %u shutter %u\r\n", reg_read(0x00), mb.motion, mb.dx,
                         mb.dy, mb.squal, ((uint16_t)mb.shutter_hi << 8) | mb.shutter_lo);
        delay(20);
    }
}

// ---------------- 速度の推定 ----------------
#include "sensor.hpp"

// 1カウントあたりの角度 [rad]。Bitcraze Flow deck の値 (4.2度 / 35画素) を初期値に使い、
// 手で動かした実測で合わせ込む
float Flow_rad_per_count = 4.2f * DEG_TO_RAD / 35.0f;
// ジャイロ補正の符号 (機体が回転したときの見かけの動きを打ち消す)。
// 実測 (その場で傾けるテスト): rate_x ≒ -Roll_rate, rate_y ≒ -Pitch_rate (大きさの比 ≒ 1.0)
float Flow_gyro_sign_x = 1.0f, Flow_gyro_sign_y = -1.0f;

volatile float Flow_rate_x = 0.0f, Flow_rate_y = 0.0f;      // [rad/s] センサー生の角速度
volatile float Flow_vel_right = 0.0f, Flow_vel_fwd = 0.0f;  // [m/s] 右向き, 奥向き
volatile float Flow_pos_right = 0.0f, Flow_pos_fwd = 0.0f;  // [m] 積算位置
volatile uint8_t Flow_squal = 0;
volatile int32_t Flow_sum_x = 0, Flow_sum_y = 0;

static uint8_t div_count = 0;
static uint32_t last_us  = 0;

// loop_400Hz から毎周期呼ぶ (内部で 100Hz に間引く)
void flow_update(void) {
    if (!flow_ok) return;
    if (++div_count < 4) return;
    div_count = 0;

    uint32_t now = micros();
    float dt     = (last_us == 0) ? 0.01f : (now - last_us) * 1e-6f;
    last_us      = now;
    if (dt <= 0.0f || dt > 0.1f) dt = 0.01f;

    MotionBurst mb;
    if (!read_burst(&mb)) return;
    Flow_squal = mb.squal;
    Flow_sum_x += mb.dx;
    Flow_sum_y += mb.dy;

    Flow_rate_x = mb.dx * Flow_rad_per_count / dt;
    Flow_rate_y = mb.dy * Flow_rad_per_count / dt;

    // 実測: 右へ動かすと dx が正、奥へ動かすと dy が負
    float h  = (float)Range / 1000.0f;  // 下向き距離センサー [m]
    float wr = Flow_rate_x + Flow_gyro_sign_x * Roll_rate;
    float wf = -Flow_rate_y + Flow_gyro_sign_y * Pitch_rate;
    float vr = wr * h, vf = wf * h;

    // 軽いローパス
    const float a  = 0.3f;
    Flow_vel_right = Flow_vel_right + a * (vr - Flow_vel_right);
    Flow_vel_fwd   = Flow_vel_fwd + a * (vf - Flow_vel_fwd);
    Flow_pos_right += Flow_vel_right * dt;
    Flow_pos_fwd += Flow_vel_fwd * dt;
}

// ---------------- 表示コマンド ----------------
static uint32_t stream_until = 0, last_print = 0;
static uint8_t stream_kind   = 0;  // 1: 'o' カウント, 2: 'v' 速度

void flow_stream_start(void) {
    if (!flow_ok) {
        USBSerial.println("Flow sensor not available");
        return;
    }
    Flow_sum_x = Flow_sum_y = 0;
    stream_kind  = 1;
    stream_until = millis() + 10000;
    USBSerial.println("Flow: 10s. columns: total_x total_y squal");
}

void flow_velocity_stream_start(void) {
    if (!flow_ok) {
        USBSerial.println("Flow sensor not available");
        return;
    }
    Flow_pos_right = Flow_pos_fwd = 0.0f;
    stream_kind                   = 2;
    stream_until                  = millis() + 15000;
    USBSerial.println("Vel: 15s. columns: t h[m] rate_x rate_y[rad/s] roll_rate pitch_rate[rad/s] v_right v_fwd[m/s] pos_right pos_fwd[m] squal");
}

void flow_parking_update(void) {
    if (!stream_until) return;
    uint32_t now = millis();
    if ((int32_t)(now - stream_until) >= 0) {
        stream_until = 0;
        USBSerial.println("Flow: end");
        return;
    }
    if (stream_kind == 1 && now - last_print >= 250) {
        last_print = now;
        USBSerial.printf("%6ld %6ld %3u\r\n", (long)Flow_sum_x, (long)Flow_sum_y, Flow_squal);
    } else if (stream_kind == 2 && now - last_print >= 100) {
        last_print = now;
        USBSerial.printf("%5.1f %5.3f %6.2f %6.2f %6.2f %6.2f %6.3f %6.3f %6.3f %6.3f %3u\r\n",
                         (15000 - (int32_t)(stream_until - now)) / 1000.0f, Range / 1000.0f, Flow_rate_x, Flow_rate_y,
                         Roll_rate, Pitch_rate, Flow_vel_right, Flow_vel_fwd, Flow_pos_right, Flow_pos_fwd, Flow_squal);
    }
}
