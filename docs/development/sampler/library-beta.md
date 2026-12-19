# Webファイラーの無料ライブラリ（β）

## 動作確認

リポジトリ直下で `python3 -m http.server 8793 --bind 127.0.0.1 --directory docs` を起動し、`http://127.0.0.1:8793/sampler-ui/?demo` を開く。素材は `docs/Sample_Sound/` にあるので、配信の起点は `docs/` にする。

- Libraryで検索、種類の絞り込み、Play／Stop、Preview padsを試す。試聴はブラウザで行う。
- Try → Try in demoで一覧への追加を確認する。デモの追加分は再読み込みで消える。
- 実機は対応するβファームとβ版Pagesの両方が必要。File Editorから開くとAdd to SDが使える。旧ファームは閲覧・試聴のみ。
- SampleはSampleタブ、BeatはBeat Files、Sample KitはSample → Open Kit、Beat KitはBeat → Pad Assignment → Open Kit、Projectは本体のProjectメニューから開く。SDに追加しても演奏中の設定を自動で置き換えない。
- 手元のSDで同名ファイル、容量不足、Project転送中断と再試行を確認する。中断時に保存済みの音源は隠しフォルダに残り、再試行時に内容が一致したものを再利用する。
- `node --test docs/sampler-ui/converter/*.test.mjs docs/sampler-ui/library/*.test.mjs` で形式・参照・中断時のテストを実行する。

## 掲載データ

`docs/sampler-ui/library/catalog.json` は掲載許諾を確認した無料素材のリスト。試作は効果音5点と、それらから端末側のブラウザで組み立てるSample Kit・Beat Kit・Project。公開前に掲載対象を確定する。

- 単体は `title`、`tag`、`file`、`size`（バイト数）、`crc`（CRC32の符号なし整数）を指定する。kindはsamples（既定）、loops（WAV、MP3、MIDI）、kits（KTKIT）。URLはJSモジュールを基準に解決する。音声試聴はWAVとMP3に対応する。
- kitsには `kitType` として `sample` または `beat` を指定する。FX Padsは既存の `FX Pads.ktkit` がBeat用、`FX Pads Sample.ktkit` がSample用。両方を同じSDに保存できる。
- 効果音パックは `sounds` に単体WAV名を表示順で指定する。44バイトヘッダー、モノラルPCM16、2秒以内。単体にはframesとrateも指定する。
- 書き出し済みのProjectはkindをprojectsとし、JSONのsizeとcrc、付属ファイルの `assets` 配列（各要素はfile、size、crc）を指定する。素材はJSONと同名の拡張子を除いた名前に `_assets` を付けたフォルダへ置く。Project v11のWAV・KTSYNTHと内蔵音源参照が対象。外部Musicを参照するものは対象外。
- サイズとCRCは転送時の破損検出に使う。販売・購入者認証は別サービスの設計確定後に扱う。非公開素材をPagesに入れない。

## 本体との通信

状態APIの `libraryImport: 1` とProject用の `projectFormat: 11` を確認する。一覧取得の `?capacity=1` でSDの空きバイト数を取得する。取得不可の場合は -1。保存先は種類ごとのルートで、PUTには `?createOnly=1` を指定する。Projectの音源は `projects/<名前>_assets/` 直下に限ってGETと新規PUTが可能。最後にJSONを保存する。
