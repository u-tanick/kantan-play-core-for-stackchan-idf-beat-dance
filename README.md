# KANTAN Play Core — Beat Dance Edition (v1.2.1)

> [!IMPORTANT]
> **Unofficial Community Mod / 非公式カスタムファームウェア**
> 本リポジトリは、[U1Nagata/KANTAN_Play_core](https://github.com/U1Nagata/KANTAN_Play_core)（公式 KANTAN Sampler）をベースに、Stack-chan との無線ビート同期ダンスおよび 90s テクノ／ライブ DJ パフォーマンス向けに拡張した**非公式カスタムファームウェア**です。
> 本改変版（Beat Dance Edition）に関する不具合報告やご質問は、公式サポートではなく本リポジトリの Issues へお寄せください。

| 項目 | 内容 |
|---|---|
| **公式ベース版 (Official Base)** | `KANTAN Sampler 0.9.36` (`409b7b58`) — [U1Nagata/KANTAN_Play_core](https://github.com/U1Nagata/KANTAN_Play_core) |
| **カスタム版 (Mod Version)** | **Beat Dance Edition `v1.2.1`**（`TB-303` + `TR-808` + `TR-909` 同時再生時の `EFCT` 操作応答性を高速化） |
| **上流ドキュメント (Upstream README)** | [docs/README_UPSTREAM.md](docs/README_UPSTREAM.md) |
| **連携 Stack-chan リポジトリ** | [u-tanick/stackchan-idf-beat-dance](https://github.com/u-tanick/stackchan-idf-beat-dance) |
| **Web Flasher (KANTAN Sampler)** | <https://u-tanick.github.io/kantan-play-core-for-stackchan-idf-beat-dance/> |
| **Web Flasher (Stack-chan)** | <https://u-tanick.github.io/stackchan-idf-beat-dance/> |

![Beat Dance Edition システム全体図](docs/images/system_overview.png)

---

## クイックスタート (Web Flasher & セットアップ)

PC に開発環境を入れなくても、Google Chrome / Microsoft Edge からすぐに導入できます。

### Step 1: 1 クリック Web Flasher で書き込み

1. KANTAN Play core（M5Stack CoreS3 + KANTAN Play base）を PC に USB 接続します。
2. [KANTAN Sampler Beat Dance Web Flasher](https://u-tanick.github.io/kantan-play-core-for-stackchan-idf-beat-dance/) を開きます。
3. 画面の案内に従って 1 クリックでファームウェア（`v1.2.1`）を書き込みます。

### Step 2: 90s サウンドパックを microSD に配置

1. Web Flasher ページから **`beat-dance-90s-sound-pack.zip`**（約 779 KB / 11 音源ファイル + `README_SD.txt`）をダウンロードします。
2. ZIP を解凍し、中の **`sampler/`** フォルダごと microSD カードのルート直下へコピーします（`/sampler/kits/`、`/sampler/samples/` がルート直下に配置される構成）。
3. microSD を KANTAN Play core に挿して電源を入れます。

> [!NOTE]
> **同梱サウンドパックの権利・商標について**
> 配布している 90s サウンドパックは **100% オリジナルの Python DSP 合成音源**であり、市販サンプリング素材や実機 ROM 波形は一切使用していません。UI やファイル名に含まれるハードウェア名称（`TR-808` / `TR-909` / `TB-303` / `JD-800` 等）は音色キャラクターの目安・参照表現であり、各権利者の商標です。

### Step 3: Stack-chan と無線同期

連携する M5Stack CoreS3 Stack-chan にも [Stack-chan Beat Dance Web Flasher](https://u-tanick.github.io/stackchan-idf-beat-dance/) からファームウェアを書き込むだけで（microSD 不要）、ESP-NOW Ch 1 経由のビート／ダンス／LED 同期がすぐに動作します。

---

## 主な機能・操作チートシート

### 1. KANTAN Play ページ (`TB-303` / `TR-808` / `TR-909`)

ページを切り替えても各パートのシーケンスが止まらない**クロスページ同時再生**に対応し、ライブ演奏向けの統一操作体系を備えています。

| 操作 | 動作 |
|---|---|
| **ページ構成** | `TB-303` / `TR-808` / `TR-909`（クロスページ同時再生対応） |
| **`Fn1`** | 再生 / `BASE STOP` / `ALL STOP` |
| **`Fn2`** | 統一ミュート制御：`MUTE` / `RESTORE`（OR 復元で手動 ON 中のパッドを維持）/ `550ms` 長押しで `CLEAR` |
| **`Fn3`** | 各ページの `FREE` モード切替 |

![TB-303 / TR-808 / TR-909 パッドレイアウト図解](docs/images/kantan_303_808_909_layouts.png)

### 2. トップ行グローバル操作・ボイスルーパー・ビジュアライザ

どの演奏ページからでもアクセスできるグローバル操作行と、リアルタイム可視化キャンバスを搭載しています。

| 要素 | 内容 |
|---|---|
| **`[EFCT]`** | 12 パッド DJ エフェクトボードへ即切替 |
| **`[PLAY]`** | 再生・停止のグローバル制御 |
| **`[V-REC]`** | 1 小節 PSRAM ボイスルーパー録音（テンポ同期で自動 1 小節ループ再生） |
| **`[V-MUTE]`** | ボイスルーパーの即座ミュート／解除 |
| **Top Wave Canvas** | 16 ステップ進行インジケータ + リアルタイムオーディオ波形ビジュアライザ |

### 3. `EFCT` 12 パッド DJ エフェクトボード

ライブパフォーマンス向けに再編された 12 パッド DJ エフェクトボードを搭載しています。`Fn3` で **`HOLD`**（押下中のみ有効）と **`LATCH`**（トグル保持）を切り替えられます（`v1.2.1` では Core 0 非同期部分ストリップ描画と高速ボイスレンダリングにより、`TB-303` + `TR-808` + `TR-909` 同時再生時の操作応答性を大幅に改善しました）。

| カテゴリ | パッド | 内容 |
|---|---|---|
| **スイープ／ジェット** | `RISE` / `JET` | ライザー／フランジャー系スイープ効果 |
| **スピード変化** | `SP-UP x1.5` / `SP-DWN x0.5` | 瞬時 1.5 倍速／0.5 倍速エフェクト |
| **音色・変調** | `FIL` / `GATE` / `ROBOT` / `DLY` | フィルター / トランスゲート / 130.8 Hz クリーンサイン・リングモジュレータ (`ROBOT`) / ディレイ |
| **ビートリピート** | `REP 4` / `REP 2` / `REP 1` / `REP 0.5` | 4 拍〜0.5 拍のステップ同期ビートリピート |

![モード構成 & EFCT 12 パッド DJ エフェクトボード図解](docs/images/kantan_modes_and_efct.png)

### 4. ハードウェア操作チートシート

| 操作子 | 割り当て機能 |
|---|---|
| **`KNOB`（上下フリック）** | 演奏ページの切替 |
| **`KNOB_K`（押込み）** | メニューを開く（`Stack-chan` 探索メニュー等） |
| **`ENC2`（回転 / 押込み）** | ラッチ式スピード／ピッチ変更（`0.60x` 〜 `1.50x`） / 押込みで **`1.00x` 即リセット** |
| **`ENC3`（回転）** | ライブ BPM 調整（`60` 〜 `200`、デフォルト BPM は緑ハイライト表示） |
| **`SIDE_1` / `SIDE_2`** | 32 種類のビートパターン選択 |

![KANTAN Play core ハードウェア操作ガイド](docs/images/kantan_hardware_controls.png)

### 5. マルチ Stack-chan 無線スキャン & 3 段階シンクロダンス連動 (v1.2.0)

- **`KNOB_K` → `Stack-chan`** から周囲の Beat Dance 対応 Stack-chan を ESP-NOW で無線スキャンできます（RSSI 順・最大 8 台表示）。
- **`ALL (Broadcast)`** での全台同時送信に加え、複数台の MAC アドレスを個別チェックしての選択送信に対応し、microSD の `/sampler/stackchan_peers.json` に自動保存されます。
- **3 段階シンクロダンス連動（v1.2.0）**: 演奏状態に応じて 16 バイト ESP-NOW パケットにダンスモードを自動付与（Baseline のみ = **左右首振り Sway** / カスタム 90s 1 ページ = **八の字 ∞ Figure-8** / 声ループ再生・EFCT・カスタム 2 ページ以上 = **V 字ホップ V-Hop**）し、CLAP / CRASH / 上段アクセント打鍵時は専用アクセントフラグを送信します。

---

## ソースからビルド (PlatformIO)

ローカル環境でビルドする場合は PlatformIO を使用します。

```sh
pio run -e sampler_check_s3
# USB 書き込みを行う場合:
# pio run -e sampler_check_s3 -t upload
```

上流のシステムアーキテクチャ、HTTP API、ソング形式、詳細な開発・ビルド手順については、保存済みの上流ドキュメントを参照してください。

- 上流 README: [docs/README_UPSTREAM.md](docs/README_UPSTREAM.md)
- 開発ドキュメント一覧: [docs/development/README.md](docs/development/README.md)

---

## ライセンス・クレジット (License & Credits)

- **本体リポジトリ**: **MIT License** — `Copyright (c) 2025 InstaChord Corp.`（詳細は [LICENSE](LICENSE) を参照）
- **`main/kantan-music/` (KANTAN Music API)**: **KANTAN Music 準拠 (Compliant with KANTAN Music)** — 本フォルダ内には個別ライセンス条件が適用されます（詳細は [main/kantan-music/LICENSE_KANTAN_MUSIC.md](main/kantan-music/LICENSE_KANTAN_MUSIC.md) を参照）
- **Upstream Authors**: InstaChord Corp. / [U1Nagata/KANTAN_Play_core](https://github.com/U1Nagata/KANTAN_Play_core)（`KANTAN Sampler 0.9.36`）
- **Beat Dance Edition Mod**: `u-tanick` ([kantan-play-core-for-stackchan-idf-beat-dance](https://github.com/u-tanick/kantan-play-core-for-stackchan-idf-beat-dance) / [stackchan-idf-beat-dance](https://github.com/u-tanick/stackchan-idf-beat-dance))
