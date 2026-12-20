# m5stampfly-aki310

M5StampFly で「クリスマスっぽい動き」（光・音・曲に合わせたダンス飛行）を作る遊びのリポジトリ。

## フォルダ構成

| フォルダ | 役割 | ビルド |
|---|---|---|
| [christmas/](christmas/) | LED（赤/緑）＋ブザーでジングルベルを鳴らすだけのスケッチ。モーターは回さない | arduino-cli |
| [christmas_dance/](christmas_dance/) | 机の上でのリズム体験。曲に合わせてモーターを短くパルス駆動し、上下左右に「ノる」動きを出す（飛ばない）。シリアルコマンドで操作 | arduino-cli |
| [stampfly_dance/](stampfly_dance/) | 公式ファームウェア（m5stack/M5StampFly）をベースにした飛行用ファーム。ダンス飛行（せまめ／ひろめ）、水平トリム、オプティカルフローによる位置保持を追加 | PlatformIO |

詳細は [stampfly_dance/README.md](stampfly_dance/README.md) を参照。

## ハードウェア

- M5StampFly（StampS3 / ESP32-S3）。USB-C で PC と接続（通常 COM3）
- 操縦は Atom JoyStick（ESP-NOW）

## ビルド方法

### arduino-cli（christmas, christmas_dance）

```
arduino-cli compile --fqbn esp32:esp32:m5stack_stamp_s3:CDCOnBoot=cdc christmas_dance
arduino-cli upload  --fqbn esp32:esp32:m5stack_stamp_s3:CDCOnBoot=cdc -p COM3 christmas_dance
```

esp32 core 3.x で確認済み。

### PlatformIO（stampfly_dance）

```
cd stampfly_dance
python -m platformio run -t upload --upload-port COM3
```

## 現在の状況（2026-12-20）

- [x] LED＋ブザーでクリスマスソング
- [x] 机上でリズムに合わせたモーターパルス
- [x] 公式ファームにダンス飛行モードを追加（せまめ／ひろめ）
- [x] 水平トリムのキャリブレーション（USB コマンド）
- [x] 内蔵オプティカルフローセンサー（PMW3901）の読み出し、速度推定、傾き補償
- [x] 位置保持を組み込み（ビルド・書き込み済み）
- [ ] 位置保持の飛行テストとゲイン調整
- [ ] 安定ホバー上でのダンス飛行テスト

## ライセンス

stampfly_dance は公式ファームウェア（MIT）の派生です。PMW3901 のレジスタ初期化表は Bitcraze_PMW3901（MIT）に由来します。
