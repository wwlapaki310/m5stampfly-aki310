# christmas

いちばんシンプルなスケッチ。M5StampFly のブザーでジングルベルを鳴らし、それに合わせて LED を赤と緑に交互に光らせる。

- モーターのピンは LOW に固定しているので、プロペラは回らない
- バッテリー不要（USB 給電だけで動く）

## 使用ピン

| 用途 | ピン |
|---|---|
| ブザー | G40 |
| 機体 LED（WS2812 ×2） | G39 |
| StampS3 LED | G21 |

## ビルド

```
arduino-cli compile --fqbn esp32:esp32:m5stack_stamp_s3:CDCOnBoot=cdc christmas
arduino-cli upload  --fqbn esp32:esp32:m5stack_stamp_s3:CDCOnBoot=cdc -p COM3 christmas
```

メモ: 音名の定数は `N_C5` などの名前にしている。`G5` などは Arduino のピン名とぶつかるため。
