# 主な仕様

## 本体と操作

- 対応ハードウェア：M5Stack CoreS3 SE / ESP32-S3
- 演奏パッド：12個
- Fnボタン：3個
- モード：SOUND / PLAY / REC / FX
- 内蔵マイク、タッチパネル、加速度センサー
- スピーカー、ヘッドホン出力、外部音声入力
- microSD、USB、BLE MIDI、Grove端子

## 音声

- 再生出力：48kHz
- マイク録音：32kHz。処理後に48kHz再生用データへ変換
- サンプル：最大20秒
- オーディオビート：最大20秒。読み込み時のBeat Repeat初期値は1回
- オーディオビートとサンプラー音源のPCMを合わせて最大5MiB（5,242,880バイト）
- 内部音声：mono / PCM16
- 出力直前にピークリミッターを適用

オーディオビートが長いほど、サンプラー音源に使える容量と録音できる長さは減ります。実際の録音上限は空きメモリにも左右されます。

## 対応ファイル

| 用途 | 形式 |
|---|---|
| サンプル | WAV、MP3 |
| オーディオビート | WAV、MP3 |
| パターンビート | MID、MIDI |
| Music Player | WAV、MP3 |
| サンプルキット / ビートキット | 自己完結型 `.ktkit` 単一ファイル |
| Project | JSONと対応する音声フォルダー |
| Performance Recording | WAV |

WAV / MP3はmono / stereoを受け付けます。本体内部では用途に合わせて変換されます。

## 音楽設定

- Key：12キー
- Scale：Pentatonic、Major、Chromatic、Blues、Japanese、Minor、Pentatonic Min、Dorian、Mixolydian
- Tuning：A=425〜455Hz、1Hz単位
- Octave：Bass / Melody / Chordで-2〜+2
- Pitch Bend：Bass / Melodyで1 Semitoneまたは1 Octave
- ビート Repeat：1 / 2 / 4
- Note Grid：8 / 16 / 32 / 64 / 128
- Swing：0 / 25 / 50 / 75 / 100%

## 主な保存先

| 内容 | SDカード上の場所 |
|---|---|
| サンプル | `/sampler/samples/` |
| ビート | `/sampler/loops/` |
| サンプルキット | `/sampler/kits/` |
| Project | `/sampler/projects/` |
| Music | `/sampler/music/` |
| Performance Recording | `/sampler/recordings/` |

通常はフォルダーを直接操作せず、ファイルエディタまたは本体メニューを使います。
