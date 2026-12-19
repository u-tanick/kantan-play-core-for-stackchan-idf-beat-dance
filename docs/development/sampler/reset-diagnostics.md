# Sampler 再起動の調査

System → Info の末尾は今回の起動理由。POWER は電源投入扱いで、電源断の有無や原因は特定できない。SW はソフトウェア再起動。いずれも以前の SD ログは更新しない。

異常再起動後、SD がマウントできればルートの `KANTAN_Sampler_reset.txt` に最新の1件を保存する。起動メッセージの (SD log) は書き込み成功時のみ表示する。調査にはこのファイルと、給電方法、周辺機器、停止中か演奏中か、最後に行った操作を記録する。再現試験は同じプロジェクトで条件を一つずつ変える。

- PANIC は例外など、INT-WDT / TASK-WDT / WDT は監視タイマー、BROWNOUT / POWER-DIP は電源系の検出を示す。電源断やリセットの種類によっては直前の記録が残らない。
- snapshot_valid が 1 の場合のみ、前回のメインループの約5秒ごとの観測値を参照する。処理が止まると観測も止まる。uptime_ms は最後の観測時点。内部ヒープと各タスクのスタック余裕はバイト単位。タスク未生成でも 0 になる。
- mode は SOUND / PLAY / REC / FX、page は Sample / Melody / Chord / Beat / Bass / Music、input は Off / USB MIDI Host / USB MIDI Device / USB Keyboard / BLE MIDI / USB Gamepad の各0始まり。section は1始まり。
- flags は16進数。下位ビットからループ再生、ループ録音有効、メニュー、パッド録音、高速クロック、ファイラーQR、Wi-Fi更新、処理中画面。
- auto_update_interrupted が 1 なら自動更新確認から画面復帰までの間に異常再起動した。次の起動で自動確認を1回見送る。設定値は変更しない。
- last_stored_dump_may_be_older はフラッシュに残っていた例外情報。今回と別の障害の可能性がある。同じファームでも古い記録の可能性があるため、複数回のログを比較する。boot_elf は起動したファーム、ダンプの elf は例外を記録したファーム。後者の SHA-256 に一致する firmware.elf で pc と bt を変換する。公開バージョン番号だけで照合しない。

```sh
shasum -a 256 firmware.elf
~/.platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32s3-elf-addr2line -f -C -i -p -e firmware.elf "$pc" $bt
```

実機の既存ダンプを調べる場合は、全消去や書き込みの前に coredump パーティションを保全する。生ダンプにはメモリ中の個人情報が含まれる可能性があるため公開しない。
