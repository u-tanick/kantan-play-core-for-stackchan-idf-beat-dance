# ファイルエディタ

ファイルエディタは、PCやスマートフォンからKANTAN SamplerのSDカード内ファイルを管理する画面です。

サンプルタブとビートタブでは、内蔵PresetまたはSD上のサンプルをパッドへAssignできます。サンプルのStart / End、Pitch、Volumeなどは本体で編集します。

## ファイルエディタでできること

- サンプル、ビート、Kit、Project、Musicファイルの表示
- SDカードへのUpload
- PCやスマートフォンへのDownload
- Rename、Delete
- SDカード内のフォルダー作成と表示先の切り替え
- サンプルのPreviewとパッドへのAssign
- Sample KitとBeat Kitの読み込み・保存
- ビートの試聴・区間選択・Assign
- LibraryからSDカードへの保存

ビートやサンプルを `Assign` すると、本体の演奏内容が変わります。現在の演奏を残すには、先に本体でProjectを保存してください。

## 開く前の準備

1. KANTAN SamplerをWi-Fiへ接続します
2. 本体メニューから`ファイルエディタ`を選びます
3. 画面に表示されたQRコードまたはアドレスを、同じWi-Fiに接続したPCやスマートフォンで開きます

ファイルエディタを開いている間は、ファイル保護のため本体の演奏機能が制限されます。

## サンプルをAssignする { #assign-sample }

1. `Sample`タブを開きます
2. `Pad Assignment`で割り当て先パッドを選びます
3. `Location`を選びます
4. 使いたいサンプルのファイル名をタップして音を確認します
5. `Assign`を押します

<!-- IMAGE FILE-01: Sampleタブ全体。Pad AssignmentとLocationが同時に見える画面。 -->

`Beat`タブでは最初に`Beat Pattern`が開きます。本体がPattern Beatモードのときは、`Pad Assignment`を開き、`Beat Pads`で割り当て先を選びます。内蔵音源かSD上のWAV／MP3を`Assign`します。サンプルを差し替えても、パターンに記録された演奏は保持されます。

音源が入っているパッドは、パッドをタップすると試聴できます。再生中は`Playing · Tap to stop`と表示され、同じパッドやファイル名をもう一度タップすると停止します。

PCでは、音名の左のハンドルをパッドへドラッグしても割り当てられます。SD上のファイルをダウンロード、名前変更、削除するには、一覧右上の `Manage Files` を押します。`Done` で割り当て画面に戻ります。

## ビートを選ぶ

1. `Beat` → `Beat Pattern` で `Location` を選びます。内蔵パターンは `Device`、SD上のファイルは `SD / Beat` またはその下のフォルダーにあります。
2. SD上のMIDI、WAV、MP3は `Settings` を開きます。MIDIはトラックや小節範囲、音声はループ範囲を選びます。
3. 対応ファームでは `Preview on Device` で本体から音を聞けます。`Assign` でビートを切り替えます。Audio Beatの登録時は元のビートと録音ループが置き換わります。

### MIDIの設定をSDカードに保存する

1. `Beat Pattern` → `Upload` から .mid または .midi を選び、`MIDI Settings` を開きます。
2. ドラムのトラックと音の並び（GM／半音順）、ベース、必要に応じてメロディーとコードのアルペジエーターを設定します。
3. `Start Bar` と `Bars`（1、2、4小節）で、テンポが一定の20秒以内の区間を選びます。`Preview on Device` ではドラムとベースを試聴できます。
4. `Save to SD` を押します。演奏データと設定が1つのMIDIファイルに保存され、現在のビートはそのまま残ります。

本体の `Select Beat` → `SD Card` で設定済みのファイルを選ぶと、その設定で読み込まれます。設定のないMIDIでは従来どおり音の並びを選びます。

保存済みの設定を変更するときは、ファイルの `Settings` を開き、`Save Settings` で上書きします。`Assign` は現在のビートに適用する操作です。

### 長いWAV・MP3の一部を使う

`Loop Range` で全体、半分、4分の1を選び、`Section` で使う区間を指定します。1区間は0.5〜20秒です。SDに転送できない大きな素材は、`Upload` で端末のファイルを1つ選び、`Open Beat Settings` を押します。

`Auto Trim Loop` は初期状態でオンです。先頭と末尾の余白、音の繰り返しやテンポを確認し、補正できる場合は分割前に長さを調整します。意図した休符まで短くなったときはオフにしてください。

分割した区間は試聴時に一時的にSDへ転送され、`Assign` すると別名のWAVとして残ります。元のファイルは変更されません。区間選択はファイルエディタ専用です。

## Libraryから素材を追加する

`Library` で素材を選び、`Add to SD` で保存します。保存後は使いたい画面で開きます。FX Padsは `Sample Kit` と `Beat Kit` の2種類があるので、用途に合わせて選んでください。Projectは本体のメニューで読み込みます。

## キットを開く・保存する

`Sample`のパッド上ではSample Kitを、`Beat`の`Pad Assignment`ではBeat Kitを操作できます。

- `Open Kit`でフォルダーとキットを選びます。各画面に対応する種類のキット（.ktkit）が表示されます。
- `Save`で表示中のキットに上書きします。保存先がまだない場合は、新しい名前とフォルダーを指定できます。
- `Save As…`で別の名前やフォルダーに新規保存します。
- キットファイルのアップロードや名前変更などは、`Open Kit`内の`Manage Kit Files`にあります。

Beat Kitを開くとBEATパッドの音源と設定が切り替わります。現在のビートパターンは保持されます。

### Locationの意味

| 表示例 | 内容 |
|---|---|
| `Device Preset` | KANTAN Sampler本体に内蔵されたサンプル |
| `SD / Samples` | SDカードのサンプル用ルートフォルダー |
| `SD / Samples / Drum` | SDカード内のDrumフォルダー |
| `SD / Samples / Song1` | SDカード内のSong1フォルダー |

選択した場所の音だけが一覧に表示されます。Device PresetとSDファイルが同じ一覧へ混ざることはありません。

## ファイルをUploadする

1. 保存先の`Location`を選びます
2. `Upload` を押し、ファイルを表示された領域へドラッグ＆ドロップするか、領域を押して選びます
3. `Upload files`を押します
4. 進捗が完了するまで待ちます

複数ファイルを選んだ場合も、SDカード保護のため1件ずつ保存されます。

## タブと対応形式

| タブ | 主なファイル |
|---|---|
| サンプル（`Sample`） | WAV、MP3、Sample Kit（KTKIT） |
| ビート（`Beat`） | WAV、MP3、MID、MIDI、Beat Kit（KTKIT） |
| Project | JSON |
| Music | WAV、MP3 |
| Synth | SF2、WAV、MP3、KTSYNTH |
| Library | サンプル、Sample Kit、Beat Kit、Project |

!!! warning
    Upload、Rename、Deleteの処理中は、本体の電源を切ったりSDカードを抜いたりしないでください。

## ファイルエディタを終了する

本体で別の操作を行うとファイルエディタを終了します。ファイル処理が進行中でないことを確認してから終了してください。
