# m5stampfly-aki310

M5StampFly で「クリスマスっぽい動き」（光・音・曲に合わせたダンス飛行）を作る遊びのリポジトリ。

## フォルダ構成

| フォルダ | 役割 | ビルド |
|---|---|---|
| [christmas/](christmas/) | LED（赤/緑）＋ブザーでジングルベルを鳴らすだけのスケッチ。モーターは回さない | arduino-cli |
| [christmas_dance/](christmas_dance/) | 机の上でのリズム体験。曲に合わせてモーターを短くパルス駆動し、上下左右に「ノる」動きを出す（飛ばない）。シリアルコマンドで操作 | arduino-cli |
| [stampfly_dance/](stampfly_dance/) | **最終版**。公式ファームウェア（m5stack/M5StampFly）がベース。①飛ばない地上モードと②飛ぶモードの両方が入っている。水平トリムとオプティカルフローによる位置保持も追加 | PlatformIO |

詳細は [stampfly_dance/README.md](stampfly_dance/README.md) を参照。

## 遊び方（stampfly_dance を書き込んだ状態）

書き換えなしで 2 つのモードを使い分けられる。起動したら 15 秒ほど動かさずに置いておく。

| モード | 始め方 | 止め方 |
|---|---|---|
| ① 飛ばない（地上モード） | アームせずに置いたまま、コントローラーの **FLIP**（右スティックの押し込み）。ピッ・ピッ・ピッの 3 秒後にモーターが低回転でパルス駆動して揺れる | FLIP をもう一度／スティックを倒す／曲が終わる |
| ② 飛ぶ | AtomS3 の画面クリックでアーム → 自動離陸。離陸が終わったら **FLIP** でダンス | FLIP をもう一度／スティックを倒す |

- ② はまだ不安定で流れる。広い場所で、墜落する前提で
- 地上モードでは、プロペラの周りに物や手がないことを確認する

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

## 現在の状況（2026-12-25）

- [x] LED＋ブザーでクリスマスソング
- [x] 机上でリズムに合わせたモーターパルス
- [x] 公式ファームにダンス飛行モードを追加
- [x] 水平トリムのキャリブレーション（USB コマンド）
- [x] 内蔵オプティカルフローセンサー（PMW3901）の読み出し、速度推定、傾き補償
- [x] 位置保持を組み込み（ビルド・書き込み済み）
- [x] 最終版：①飛ばない地上モード／②飛ぶモードの 2 パターンに整理（2026-12-25）
- [ ] 位置保持のゲイン調整と安定ホバー（未完了）

## ライセンス

stampfly_dance は公式ファームウェア（MIT）の派生です。PMW3901 のレジスタ初期化表は Bitcraze_PMW3901（MIT）に由来します。
