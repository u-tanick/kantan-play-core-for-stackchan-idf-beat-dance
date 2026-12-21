# KANTAN Sampler ビート32種・試聴用メモ

各MIDIは4/4拍子の2小節。トラック1がDrums（Ch 10）、トラック2がBass（Ch 1）、トラック3がMelody（Ch 2）、トラック4がChord（Ch 3）。WEBファイラーで読み直すときはMelodyとChordにそれぞれトラック3と4を選び、「Start Bar」を1、「Bars」を2に設定する。DAWではファイルのテンポを採用し、タイミングを比較する際は再クオンタイズを切る。音色は本体のキットとBass設定に依存する。

## 編曲の出典

既存9組のデータはファーム内の各配列から抽出。新規23組は以下のパブリックドメイン楽譜の短い楽節を編曲した。現代の録音、参考記事のMIDIや譜例は使用していない。catalog.csv の Source は低音の主な素材を示す。

- **B12 / B13**　J.S.バッハ《平均律クラヴィーア曲集》第1巻、前奏曲 BWV 846。第1小節と、第2または第3小節の分散和音を低域に移した。各小節前半の8音を反復、一部を抜き出し、音価を拡大または短縮。[Franz Kroll校訂、Bach-Gesellschaft 第14巻、1866年、#173661](https://imslp.org/wiki/Well-Tempered_Clavier,_Book_1,_BWV_846-869_(Bach,_Johann_Sebastian))
- **M**　モーツァルト《ピアノソナタ K.545》第1楽章第1小節の左手。アルベルティ・バスを移調、反復。Bossa Novaでは低音と上声の2音を抜粋。[Breitkopf & Härtel、1878年](https://imslp.org/wiki/Piano_Sonata_K.545_%28Mozart%2C_Wolfgang_Amadeus%29)
- **V**　ベートーヴェン《交響曲第5番》第1楽章冒頭の2つの動機。各小節に1動機を配置し、弱起の移動、音価の拡大・縮小、反復で変化を付けた。[Breitkopf & Härtel、1862年、版番号B.5](https://imslp.org/wiki/Symphony_No.5%2C_Op.67_%28Beethoven%2C_Ludwig_van%29)
- **hab**　ビゼー《カルメン》第1幕「ハバネラ」冒頭の伴奏リズムを4拍子に反復し、Mの音列をこのリズムに置いた。[Choudens初版、1875年、#108884](https://imslp.org/wiki/Carmen_(Bizet,_Georges))

新規の打楽器はBWV 846の冒頭2小節の16分音符の流れを打楽器に配分した編曲。打点を間引き、一部は複数の楽器に重ね、軽い打音の強弱に音高の動きを反映した。ジャンルによって裏拍を遅らせている。各ジャンルの音色や地域固有の奏法までを再現するものではない。

## アルペジエイターの刻み

全32組のBassはMIDIノート36に固定。MelodyとChordは刻みの伝達用にノート60を使い、本体では音程を取り込まない。演奏時はFREE OFFでパッドを押して音程や和音を指定する。DAWでChordトラックだけを再生した場合は単音になる。

Melodyは上記ビゼーのハバネラ伴奏の音価を倍にしたもの（H）と、ベートーヴェンの冒頭動機（V）のリズムを使用。CSVのMelody 1・2は各小節の素材で、数字は16分音符単位の後ろへの移動量。小節末を越す打点は先頭に折り返す。強い音を伸ばし、次の拍頭をまたぐようにした。

Chordはモーツァルトの左手を拍ごとにまとめた形（M）、その裏拍（off）、2・4拍（back）、2拍単位（hold）、小節単位（bar）、ビゼーのリズム（H）から選択。元のジャンルに合わせてゲートと強弱を変更している。CSVのEvents x4は4回リピート時のパターンだけのイベント数。手弾き分と合わせて上限は512件。

## 何を聴き比べるか

|番号|表示名|BPM|主な聴きどころ・調査資料|
|---|---|---:|---|
|01|Four on Floor|120|既存。キックだけで拍を確認する基準。|
|02|House|124|既存。裏拍のベースとオープンハット。|
|03|Deep House|119|長めの裏拍と細い打音。[四つ打ちの違い](https://www.musicradar.com/how-to/how-to-program-6-different-four-to-the-floor-grooves)|
|04|Tech House|126|短く切った低音とタム。03と同じキットで比較。|
|05|Disco Fever|116|既存DISCO。オクターブの切り替え。|
|06|Eurobeat|154|高速の8分と裏のハット。[Eurobeat](https://vibe-music.fumarola.it/en/styles/eurobeat)|
|07|Techno|133|一定のキックと短い低音動機。[Techno](https://www.musicradar.com/news/techno-guide-2023)|
|08|Acid|130|16分の分散和音。フィルター操作向き。|
|09|Trance|138|各拍頭を空けた低音。[Trance](https://www.musicradar.com/tuition/tech/26-trance-tips-34006)|
|10|Big Room|128|打楽器を減らして低音動機を強調。|
|11|UK Garage|132|抜いたキックと跳ねる細かい打音。[UK Garage](https://www.musicradar.com/how-to/uk-garage-tutorial)|
|12|Breakbeats|110|既存BREAK。キックとスネアの応答。|
|13|Drum & Bass|174|速いドラムとゆっくり動く低音。[ブレイクの分析](https://blog.native-instruments.com/kabuki-on-decoding-classic-breaks/)|
|14|Boom Bap|88|既存HIP HOP。重いバックビート。|
|15|Lo-Fi|86|16分の裏を遅らせて間を確保。[Lo-Fi](https://www.musicradar.com/news/beat-building-how-to-make-lo-fi-hip-hop-beat)|
|16|Trap|144|ハーフタイムのクラップと細かくなるハット。[Trap](https://www.musicradar.com/news/beginners-guide-to-trap)|
|17|Dubstep|140|同じ低音動機を広く伸ばして16と対比。[Dubstep](https://www.musicradar.com/news/the-beginners-guide-to-dubstep)|
|18|Jersey Club|138|後半にキックが集まる5打型。[Jersey Club](https://sonaa.ca/en/styles/bass/jersey-club/)|
|19|Phonk|150|金属的な打音をライドで代用。[Phonk](https://www.native-instruments.com/blogs/blog/phonk-music)|
|20|Baile Funk|130|高低のタムを使った応答。[Tamborzãoの背景](https://www.scielo.br/j/rieb/a/SWCd78kym5k9mG5RtmRLSPK/?lang=pt)|
|21|8 Beat|120|既存ROCK。8分のハットを基準にした演奏用。|
|22|City Pop|108|細かいハットと食い込むベース。[ジャンルの背景](https://www.sg.emb-japan.go.jp/JCC/E-Magazine-May-2023-City-Pop.html)|
|23|Funk|104|既存。低音の休符と強弱。|
|24|Shuffle|116|8分を2対1にして跳ねを強調。[Shuffle](https://www.drumeo.com/beat/bernard-purdie-drum-lessons/)|
|25|Jazz Swing|148|ライドと4分のベースの対比。[ジャズドラム](https://www.drumeo.com/beat/?p=6953)|
|26|Reggae|82|既存。1拍目を空けたワンドロップ。|
|27|Reggaeton|94|キックの間に入るスネアとハバネラの低音。[Reggaeton](https://www.musicradar.com/news/beat-building-how-to-produce-a-reggaeton-beat)|
|28|Bossa Nova|128|2小節でリムの位置が変化。[Bossa Nova](https://www.drumeo.com/beat/the-bossa-nova/)|
|29|Amapiano|112|シェイカーと低いタム。ログドラムの役割をキットで近似。[Amapiano](https://sonaa.ca/en/styles/house/amapiano/)|
|30|Arabian|104|Maqsumを参考に低音と高音をタムとリムに分けた。[Maqsum](https://maqamworld.com/en/iqaa/maqsum.php)|
|31|Matsuri|124|低い太鼓の連打と高い合いの手。ライドを鉦に見立てた。[和太鼓の演奏文化](https://www.japanpitt.pitt.edu/sites/default/files/contemporary_taiko_performance_in_japan_i.pdf)|
|32|Pop|100|旧POP。一定のBassに、拍をまたぐMelodyと2拍ごとのChordを重ねる。|

Viralの9組は含まない。
