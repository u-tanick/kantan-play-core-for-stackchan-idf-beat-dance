// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

static constexpr const size_t START_COUNTER_SYSTEM = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_SYSTEM)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_system, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_system[] = {
  MENU_BUILDER(mi_tree_t              ,0     , { "Menu"             , "メニュー"    }),

  // 1. Song: file lifecycle for the current song.
  MENU_BUILDER(mi_tree_t              , 1    , { "Song"             , "ソング"        }),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "New Song"        , "新しいソング"   }),
  MENU_BUILDER(mi_new_song_t          ,   3  , {   "Blank"           , "空のソング"     }),
  MENU_BUILDER(mi_tree_t              ,   3  , {   "From Genre"      , "ジャンルから作成"}),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Simple"         , "シンプル"      }, def::app::data_type_t::data_song_preset_genre_simple,   0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Pop"            , "ポップス"      }, def::app::data_type_t::data_song_preset_genre_pop,      0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Rock"           , "ロック"        }, def::app::data_type_t::data_song_preset_genre_rock,     0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Dance"          , "ダンス"        }, def::app::data_type_t::data_song_preset_genre_dance,    0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Funk"           , "ファンク"      }, def::app::data_type_t::data_song_preset_genre_funk,     0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "R&B"            , "R&B"          }, def::app::data_type_t::data_song_preset_genre_rnb,      0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Jazz"           , "ジャズ"        }, def::app::data_type_t::data_song_preset_genre_jazz,     0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Latin"          , "ラテン"        }, def::app::data_type_t::data_song_preset_genre_latin,    0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Acoustic"       , "アコースティック"}, def::app::data_type_t::data_song_preset_genre_acoustic, 0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Ballad"         , "バラード"      }, def::app::data_type_t::data_song_preset_genre_ballad,   0, true ),
  MENU_BUILDER(mi_load_file_t         ,    4 , {    "Specialty"      , "特殊リズム"    }, def::app::data_type_t::data_song_preset_genre_specialty,0, true ),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Open Song"       , "ソングを開く"   }),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Preset Song"    , "プリセットソング"}, def::app::data_type_t::data_song_preset_song, 0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "User Song (SD)" , "ユーザソング(SD)"}, def::app::data_type_t::data_song_users ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Extra Song (SD)", "エクストラソング(SD)"}, def::app::data_type_t::data_song_extra ),
  MENU_BUILDER(mi_save_t              ,  2   , {  "Save Song"       , "ソングを保存"   }, def::app::data_type_t::data_song_users ),
  MENU_BUILDER(mi_web_filer_t         ,  2   , {  "Song Manager"    , "ソング管理"    }),
  MENU_BUILDER(mi_reset_song_t        ,  2   , {  "Reset Song"      , "ソングデータリセット"}),

  // 2. Arrange: define the whole-song feel and structure. Arranger joins this level when merged.
  MENU_BUILDER(mi_tree_t              , 1    , { "Arrange"          , "アレンジ"       }),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Genre"           , "ジャンル"       }),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Simple"          , "シンプル"      }, def::app::data_type_t::data_song_preset_genre_simple,   0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Pop"             , "ポップス"      }, def::app::data_type_t::data_song_preset_genre_pop,      0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Rock"            , "ロック"        }, def::app::data_type_t::data_song_preset_genre_rock,     0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Dance"           , "ダンス"        }, def::app::data_type_t::data_song_preset_genre_dance,    0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Funk"            , "ファンク"      }, def::app::data_type_t::data_song_preset_genre_funk,     0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "R&B"             , "R&B"          }, def::app::data_type_t::data_song_preset_genre_rnb,      0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Jazz"            , "ジャズ"        }, def::app::data_type_t::data_song_preset_genre_jazz,     0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Latin"           , "ラテン"        }, def::app::data_type_t::data_song_preset_genre_latin,    0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Acoustic"        , "アコースティック"}, def::app::data_type_t::data_song_preset_genre_acoustic, 0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Ballad"          , "バラード"      }, def::app::data_type_t::data_song_preset_genre_ballad,   0 ),
  MENU_BUILDER(mi_load_file_t         ,   3  , {   "Specialty"       , "特殊リズム"    }, def::app::data_type_t::data_song_preset_genre_specialty,0 ),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Tempo & Groove"  , "テンポ＆グルーヴ設定"}),
  MENU_BUILDER(mi_song_tempo_t        ,   3  , {   "BPM"            , "テンポ(BPM)"   }),
  MENU_BUILDER(mi_song_swing_t        ,   3  , {   "Swing"          , "スウィング"    }),
  MENU_BUILDER(mi_offbeat_style_t     ,   3  , {   "Offbeat Control", "裏拍演奏"    }),
  MENU_BUILDER(mi_song_step_beat_t    ,   3  , {   "Step / Beat"    , "ステップ／ビート"}),
  MENU_BUILDER(mi_num_slot_t          ,  2   , {  "Number of Sections", "セクション数"}),

  // 3. Edit: musical content and section-level editing.
  MENU_BUILDER(mi_tree_t              , 1    , { "Edit"             , "編集"          }),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Chord Sequence"  , "コード進行"     }),
  MENU_BUILDER(mi_tree_t              ,   3  , {   "Load Sequence"  , "コード進行を開く"}),
  MENU_BUILDER(mi_load_progression_t  ,    4 , {    "Load Preset"   , "プリセットを開く"}, def::app::data_type_t::data_progression_preset ),
  MENU_BUILDER(mi_load_progression_t  ,    4 , {    "Load User's (SD)", "ユーザデータ(SD)"}, def::app::data_type_t::data_progression_users ),
  MENU_BUILDER(mi_save_progression_t  ,   3  , {   "Save Sequence"  , "コード進行を保存"}, def::app::data_type_t::data_progression_users ),
  MENU_BUILDER(mi_recording_t         ,   3  , {   "Recording"      , "レコーディング" }),
  MENU_BUILDER(mi_reset_progression_t ,   3  , {   "Reset Sequence" , "コード進行をリセット"}),
  MENU_BUILDER(mi_melody_edit_t       ,  2   , {  "Melody"          , "メロディ"       }),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Section"         , "セクション"      }),
  MENU_BUILDER(mi_slot_perform_style_t,   3  , {   "Play Mode"      , "演奏モード"    }),
  MENU_BUILDER(mi_slot_key_t          ,   3  , {   "Key Modulation" , "キー転調"      }),
  MENU_BUILDER(mi_slot_step_beat_t    ,   3  , {   "Step / Beat"    , "ステップ／ビート"}),
  MENU_BUILDER(mi_slot_clipboard_t    ,   3  , {   "Copy/Paste"     , "コピー/ペースト" }),
  MENU_BUILDER(mi_slot_clear_notes_t  ,   3  , {   "Clear All Notes", "全てのノートを削除" }),
  MENU_BUILDER(mi_tree_t              ,  2   , {  "Part"            , "パート"          }),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 1"          , "パート1"         }, 0),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 2"          , "パート2"         }, 1),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 3"          , "パート3"         }, 2),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 4"          , "パート4"         }, 3),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 5"          , "パート5"         }, 4),
  MENU_BUILDER(mi_part_settings_link_t,   3  , {   "Part 6"          , "パート6"         }, 5),

  // 4. Play: performance behavior shared by normal and guide play.
  MENU_BUILDER(mi_tree_t              , 1    , { "Play"             , "演奏"          }),
  MENU_BUILDER(mi_play_mode_t         ,  2   , {  "Play Mode"       , "プレイモード"   }),
  MENU_BUILDER(mi_song_autorepeat_t   ,  2   , {  "Auto Repeat"     , "オートリピート" }),
  MENU_BUILDER(mi_recording_t         ,  2   , {  "Recording"       , "レコーディング" }),

  // 5-7 intentionally match Sampler for cross-product muscle memory.
  MENU_BUILDER(mi_tree_t              , 1    , { "External Device", "外部デバイス" }),
  MENU_BUILDER(mi_external_input_source_t, 2 , { "Input Source"    , "入力ソース"   }),
  MENU_BUILDER(mi_input_status_t      ,  2   , { "Input Status"    , "入力状態"     }),
  MENU_BUILDER(mi_input_assign_link_t ,  2   , { "Input Assign"    , "入力割り当て" }),
  MENU_BUILDER(mi_ble_connection_t    ,  2   , { "BLE MIDI Connection", "BLE MIDI接続" }),
  MENU_BUILDER(mi_ble_scan_t          ,   3  , { "Scan & Connect"  , "検索して接続" }),
  MENU_BUILDER(mi_ble_action_t        ,   3  , { "Forget Device"   , "接続先を解除" }, false),
  MENU_BUILDER(mi_ble_action_t        ,   3  , { "Reset BLE Connection", "BLE接続をリセット" }, true),
  MENU_BUILDER(mi_device_info_t       ,  2   , { "Device Info"     , "デバイス情報" }),
  MENU_BUILDER(mi_portc_midi_t        ,  2   , { "UART MIDI Output", "UART MIDI出力" }),
  MENU_BUILDER(mi_tree_t              ,  2   , { "InstaChord Link", "インスタコードリンク"}),
  MENU_BUILDER(mi_iclink_port_t       ,   3  , { "Connect"         , "接続方法"   }),
  MENU_BUILDER(mi_iclink_dev_t        ,   3  , { "Play Device"     , "演奏デバイス"}),
  MENU_BUILDER(mi_iclink_style_t      ,   3  , { "Play Style"      , "演奏スタイル"}),
  MENU_BUILDER(mi_tree_t              , 1    , { "Wi-Fi"           , "Wi-Fi"       }),
  MENU_BUILDER(mi_otaupdate_t         ,  2   , { "Update"          , "ファーム更新" }),
  MENU_BUILDER(mi_wifiap_t            ,  2   , { "Wi-Fi Setup"     , "Wi-Fi設定"    }),
  MENU_BUILDER(mi_web_filer_t         ,  2   , { "File Editor"     , "ファイルエディタ" }),
  MENU_BUILDER(mi_webserver_t         ,  2   , { "Web server"      , "Webサーバ"    }),
  MENU_BUILDER(mi_tree_t              , 1    , { "System"           , "システム"     }),
  MENU_BUILDER(mi_tree_t              ,  2   , { "Control Mapping", "操作マッピング" }),
  MENU_BUILDER(mi_tree_t              ,   3  , { "Mapping 1(Device)", "マッピング1 (本体)" }),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Play Button"   , "プレイボタン" }, input_learn_source_t::play_button, def::mapping::target_t::device),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Section Button", "セクションボタン" }, input_learn_source_t::section_button, def::mapping::target_t::device),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Ext Input"     , "拡張入力"     }, input_learn_source_t::external, def::mapping::target_t::device),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "MIDI Note"     , "MIDI Note"    }, input_learn_source_t::midi_note, def::mapping::target_t::device),
  MENU_BUILDER(mi_cmap_copy_t         ,    4 , { "Copy from Mapping 2", "マッピング2からコピー" }, def::mapping::target_t::device),
  MENU_BUILDER(mi_cmap_reset_default_t ,   4 , { "Reset to Default", "デフォルトに戻す" }),
  MENU_BUILDER(mi_tree_t              ,   3  , { "Mapping 2(Song)", "マッピング2 (ソング)" }),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Play Button"   , "プレイボタン" }, input_learn_source_t::play_button, def::mapping::target_t::song),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Section Button", "セクションボタン" }, input_learn_source_t::section_button, def::mapping::target_t::song),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "Ext Input"     , "拡張入力"     }, input_learn_source_t::external, def::mapping::target_t::song),
  MENU_BUILDER(mi_input_learn_t       ,    4 , { "MIDI Note"     , "MIDI Note"    }, input_learn_source_t::midi_note, def::mapping::target_t::song),
  MENU_BUILDER(mi_cmap_copy_t         ,    4 , { "Copy from Mapping 1", "マッピング1からコピー" }, def::mapping::target_t::song),
  MENU_BUILDER(mi_cmap_delete_t        ,    4, { "Delete Mapping" , "マッピング消去" }, def::mapping::target_t::song),
  MENU_BUILDER(mi_tree_t              ,  2   , { "Velocity"       , "ベロシティ(強弱)"}),
  MENU_BUILDER(mi_imu_velocity_t      ,   3  , { "Device Button"  , "本体ボタン"  }),
  MENU_BUILDER(mi_ext_midi_velocity_t ,   3  , { "External MIDI"  , "外部MIDI入力"}),
  MENU_BUILDER(mi_tree_t              ,  2   , { "Display"        , "表示"        }),
  MENU_BUILDER(mi_lcd_backlight_t     ,   3  , { "Backlight"      , "画面の輝度"  }),
  MENU_BUILDER(mi_led_brightness_t    ,   3  , { "LED Brightness" , "LEDの輝度"   }),
  MENU_BUILDER(mi_detail_view_t       ,   3  , { "Detail View"    , "詳細表示"    }),
  MENU_BUILDER(mi_wave_view_t         ,   3  , { "Wave View"      , "波形表示"    }),
  MENU_BUILDER(mi_language_t          ,  2   , { "Language"       , "言語"        }),
  MENU_BUILDER(mi_guide_sound_t       ,  2   , { "Guide Sound"    , "ガイド音"    }),
  MENU_BUILDER(mi_tree_t              ,  2   , { "Volume"         , "音量"        }),
  MENU_BUILDER(mi_vol_midi_t          ,   3  , { "MIDI Mastervol" , "MIDIマスター音量"}),
  MENU_BUILDER(mi_vol_adcmic_t        ,   3  , { "ADC MicAmp"     , "ADCマイクアンプ" }),
  MENU_BUILDER(mi_system_info_t       ,  2   , { "System Info"       , "システム情報"      }),
  MENU_BUILDER(mi_all_reset_t         ,  2   , { "Reset All Settings", "全設定リセット"    }),
  MENU_BUILDER(mi_manual_qr_t         ,  2   , { "Web Manual"     , "Webマニュアル" }),
  nullptr, // end of menu
};
// const size_t menu_system_size = sizeof(menu_system) / sizeof(menu_system[0]) - 1;

#undef MENU_ID
#undef MENU_BUILDER
static constexpr const size_t START_COUNTER_PART = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_PART)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_part, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_part[] = {
  MENU_BUILDER(mi_tree_t          ,0  , { "Part Setting"   , "パート設定"        }),
  MENU_BUILDER(mi_program_root_t  , 1 , { "Tone"           , "音色"             }),
  MENU_BUILDER(mi_program_category_t, 2, { "Piano"         , "ピアノ"           }, 0),
  MENU_BUILDER(mi_program_category_t, 2, { "Chromatic"     , "鍵盤打楽器"       }, 1),
  MENU_BUILDER(mi_program_category_t, 2, { "Organ"         , "オルガン"         }, 2),
  MENU_BUILDER(mi_program_category_t, 2, { "Guitar"        , "ギター"           }, 3),
  MENU_BUILDER(mi_program_category_t, 2, { "Bass"          , "ベース"           }, 4),
  MENU_BUILDER(mi_program_category_t, 2, { "Strings"       , "ストリングス"     }, 5),
  MENU_BUILDER(mi_program_category_t, 2, { "Ensemble"      , "アンサンブル"     }, 6),
  MENU_BUILDER(mi_program_category_t, 2, { "Brass"         , "ブラス"           }, 7),
  MENU_BUILDER(mi_program_category_t, 2, { "Reed"          , "リード"           }, 8),
  MENU_BUILDER(mi_program_category_t, 2, { "Pipe"          , "パイプ"           }, 9),
  MENU_BUILDER(mi_program_category_t, 2, { "Synth Lead"    , "シンセリード"     }, 10),
  MENU_BUILDER(mi_program_category_t, 2, { "Synth Pad"     , "シンセパッド"     }, 11),
  MENU_BUILDER(mi_program_category_t, 2, { "Synth FX"      , "シンセFX"         }, 12),
  MENU_BUILDER(mi_program_category_t, 2, { "Ethnic"        , "民族楽器"         }, 13),
  MENU_BUILDER(mi_program_category_t, 2, { "Percussive"    , "打楽器"           }, 14),
  MENU_BUILDER(mi_program_category_t, 2, { "Sound FX"      , "効果音"           }, 15),
  MENU_BUILDER(mi_program_category_t, 2, { "Drum"          , "ドラム"           }, 16),
  MENU_BUILDER(mi_octave_t        , 1 , { "Octave"         , "オクターブ"       }),
  MENU_BUILDER(mi_voicing_t       , 1 , { "Voicing"        , "ボイシング"       }),
  MENU_BUILDER(mi_velocity_t      , 1 , { "Velocity"       , "ベロシティ値"     }),
  MENU_BUILDER(mi_partvolume_t    , 1 , { "Volume"         , "音量"            }),
  MENU_BUILDER(mi_loop_length_t   , 1 , { "Loop Length"    , "ループ長"         }),
  MENU_BUILDER(mi_anchor_step_t   , 1 , { "Anchor Step"    , "アンカーステップ" }),
  MENU_BUILDER(mi_stroke_speed_t  , 1 , { "Stroke Speed"   , "ストローク速度"  }),
  MENU_BUILDER(mi_tree_t           , 1 , { "DrumNote"       , "ドラムノート"     }),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch1"         , "ピッチ1"          }, 0),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch2"         , "ピッチ2"          }, 1),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch3"         , "ピッチ3"          }, 2),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch4"         , "ピッチ4"          }, 3),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch5"         , "ピッチ5"          }, 4),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch6"         , "ピッチ6"          }, 5),
  MENU_BUILDER(mi_drum_note_t     ,  2, { "Pitch7"         , "ピッチ7"          }, 6),
  MENU_BUILDER(mi_part_clipboard_t, 1 , { "Copy/Paste"     , "コピー/ペースト"  }),
  MENU_BUILDER(mi_save_arpeggio_t , 1 , { "Save Arpeggio"  , "パターンの保存"  }, def::app::data_type_t::data_arpeggio_users),
  MENU_BUILDER(mi_clear_notes_t   , 1 , { "Clear All Notes", "ノートをクリア"}),
  nullptr, // end of menu
};
// const size_t menu_part_size = sizeof(menu_part) / sizeof(menu_part[0]) - 1;

#undef MENU_ID
#undef MENU_BUILDER
static constexpr const size_t START_COUNTER_PLAY_MODE = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_PLAY_MODE)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_play_mode, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_play_mode[] = {
  // MENU_BUILDER(mi_play_mode_t   ,0   , { "Select Mode"       , "モード選択"        }),
  MENU_BUILDER(mi_tree_t          ,0   , { "Song"         , "ソング"        }),
  MENU_BUILDER(mi_play_mode_t , 1  , {  "Play Mode"   , "プレイモード"      }),
  MENU_BUILDER(mi_recording_t     , 1  , {  "Recoding"    , "レコーディング"     }),
  nullptr, // end of menu
};

#undef MENU_ID
#undef MENU_BUILDER
static constexpr const size_t START_COUNTER_SONG_EDIT = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_SONG_EDIT)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_song_edit, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_song_edit[] = {
  MENU_BUILDER(mi_tree_t              ,0  , { "Recording Menu"   , "レコーディングメニュー" }),
  MENU_BUILDER(mi_tree_t              , 1 , { "Jump"             , "ジャンプ"        }),
  MENU_BUILDER(mi_seq_index_t         ,  2, {  "Go to Start"     , "先頭へ移動"      }, 0),
  MENU_BUILDER(mi_seq_index_t         ,  2, {  "Go to End"       , "末尾へ移動"      }, -1),
  MENU_BUILDER(mi_tree_t              , 1 , { "Stretch / Compress", "拡張・圧縮"     }),
  MENU_BUILDER(mi_seq_resize_t        ,  2, {  "Stretch(200%)"   , "200%に拡張"      }, 4),
  MENU_BUILDER(mi_seq_resize_t        ,  2, {  "Compress(50%)"   , "50%に圧縮"       }, 1),
  MENU_BUILDER(mi_clear_seq_t         , 1 , { "Clear After Cursor", "カーソル後をクリア" }),
  MENU_BUILDER(mi_play_mode_t         , 1 , { "Play Mode"        , "プレイモード"    }),
  MENU_BUILDER(mi_exit_recording_t    , 1 , { "Exit Recording"   , "レコーディング終了" }),
  MENU_BUILDER(mi_open_main_menu_t    , 1 , { "More..."          , "詳細設定"        }),
  nullptr, // end of menu
};

#undef MENU_ID
#undef MENU_BUILDER
static constexpr const size_t START_COUNTER_AUTOSONG = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_AUTOSONG)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_autosong, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_autosong[] = {
  MENU_BUILDER(mi_song_play_menu_t    ,0     , { "Song Play Menu"   , "ソング演奏メニュー"   }),
  MENU_BUILDER(mi_auto_song_advance_t , 1    , { "Advance Mode"     , "進行方法"             }),
  MENU_BUILDER(mi_song_autorepeat_t   , 1    , { "Auto Repeat"      , "オートリピート"       }),
  MENU_BUILDER(mi_song_part_operation_t, 1   , { "Part Operation"   , "パート操作"           }),
  MENU_BUILDER(mi_play_mode_t         , 1    , { "Play Mode"        , "プレイモード"         }),
  MENU_BUILDER(mi_open_main_menu_t    , 1    , { "More..."          , "詳細設定"             }),
  nullptr, // end of menu
};

#undef MENU_ID
#undef MENU_BUILDER
static constexpr const size_t START_COUNTER_PART_QUICK_EDIT = __COUNTER__ + 1;
#define MENU_ID (__COUNTER__ - START_COUNTER_PART_QUICK_EDIT)
#define MENU_BUILDER(type, ...) (const type[]){ { def::menu_category_t::menu_part_quick_edit, MENU_ID, __VA_ARGS__ } }

static constexpr menu_item_ptr menu_part_quick_edit[] = {
  MENU_BUILDER(mi_tree_t            ,0  , { "Part Edit"      , "パート編集"   }),
  MENU_BUILDER(mi_program_root_t    , 1 , { "Tone"                 , "音色"            }),
  MENU_BUILDER(mi_program_category_t, 2 , { "Piano"                , "ピアノ"          }, 0),
  MENU_BUILDER(mi_program_category_t, 2 , { "Chromatic"            , "鍵盤打楽器"      }, 1),
  MENU_BUILDER(mi_program_category_t, 2 , { "Organ"                , "オルガン"        }, 2),
  MENU_BUILDER(mi_program_category_t, 2 , { "Guitar"               , "ギター"          }, 3),
  MENU_BUILDER(mi_program_category_t, 2 , { "Bass"                 , "ベース"          }, 4),
  MENU_BUILDER(mi_program_category_t, 2 , { "Strings"              , "ストリングス"    }, 5),
  MENU_BUILDER(mi_program_category_t, 2 , { "Ensemble"             , "アンサンブル"    }, 6),
  MENU_BUILDER(mi_program_category_t, 2 , { "Brass"                , "ブラス"          }, 7),
  MENU_BUILDER(mi_program_category_t, 2 , { "Reed"                 , "リード"          }, 8),
  MENU_BUILDER(mi_program_category_t, 2 , { "Pipe"                 , "パイプ"          }, 9),
  MENU_BUILDER(mi_program_category_t, 2 , { "Synth Lead"           , "シンセリード"    }, 10),
  MENU_BUILDER(mi_program_category_t, 2 , { "Synth Pad"            , "シンセパッド"    }, 11),
  MENU_BUILDER(mi_program_category_t, 2 , { "Synth FX"             , "シンセFX"        }, 12),
  MENU_BUILDER(mi_program_category_t, 2 , { "Ethnic"               , "民族楽器"        }, 13),
  MENU_BUILDER(mi_program_category_t, 2 , { "Percussive"           , "打楽器"          }, 14),
  MENU_BUILDER(mi_program_category_t, 2 , { "Sound FX"             , "効果音"          }, 15),
  MENU_BUILDER(mi_program_category_t, 2 , { "Drum"                 , "ドラム"          }, 16),
  MENU_BUILDER(mi_tree_t            , 1 , { "Pattern"              , "パターン"         }),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "a. Drum"             , nullptr           }, def::app::data_type_t::data_arpeggio_drum ),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "b. Bass"             , nullptr           }, def::app::data_type_t::data_arpeggio_bass ),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "c. Guitar"           , nullptr           }, def::app::data_type_t::data_arpeggio_guitar ),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "d. Piano"            , nullptr           }, def::app::data_type_t::data_arpeggio_piano ),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "e. Other"            , nullptr           }, def::app::data_type_t::data_arpeggio_other ),
  MENU_BUILDER(mi_load_arpeggio_t   ,  2, {  "f. User(SD)"         , nullptr           }, def::app::data_type_t::data_arpeggio_users),
  MENU_BUILDER(mi_partvolume_t      , 1 , { "Volume"               , "音量"            }),
  MENU_BUILDER(mi_partpan_t         , 1 , { "Pan"                  , "左右バランス"     }),
  MENU_BUILDER(mi_octave_t          , 1 , { "Octave"               , "オクターブ"       }),
  MENU_BUILDER(mi_anchor_set_t      , 1 , { "Chord Change Behavior", "コード変更時の動作"}),
  MENU_BUILDER(mi_arpeggio_edit_t   , 1 , { "Edit Pattern"    , "パターン編集"   }),
  MENU_BUILDER(mi_part_clipboard_t  , 1 , { "Copy/Paste"           , "コピー/ペースト"  }),
  MENU_BUILDER(mi_clear_notes_t     , 1 , { "Clear All Notes"      , "ノートをクリア"   }),
  nullptr, // end of menu
};

#undef MENU_ID
#undef MENU_BUILDER

void menu_control_t::openMenu(def::menu_category_t category)
{
  system_registry->menu_status.reset();

  _menu_array = getMenuArray(category);
  bool hasSubMenu = (_menu_array[1] != nullptr);
  system_registry->menu_status.setSelectIndex(0, hasSubMenu ? 1 : 0);
  system_registry->menu_status.setCurrentLevel(0);
  system_registry->menu_status.setCurrentMenuID(0);
  system_registry->menu_status.setMenuCategory( category );

  _category = category;

  system_registry->runtime_info.setGuiFlag_Menu( true );
  if (!hasSubMenu) {
    _menu_array[0]->enter();
  }
}

bool menu_control_t::enter(void)
{
  auto current_level = system_registry->menu_status.getCurrentLevel();
  auto select_index = system_registry->menu_status.getSelectIndex(current_level);
  auto current_menu_id = system_registry->menu_status.getCurrentMenuID();

  if (current_menu_id == select_index) {
    return _menu_array[select_index]->execute();
  }
  return _menu_array[select_index]->enter();
}

bool menu_control_t::exit(void)
{
  auto current_index = system_registry->menu_status.getCurrentMenuID();
  return _menu_array[current_index]->exit();
}

bool menu_control_t::inputNumber(uint8_t number)
{
  auto current_index = system_registry->menu_status.getCurrentMenuID();
  return _menu_array[current_index]->inputNumber(number);
}

bool menu_control_t::inputUpDown(int updown)
{
  auto current_index = system_registry->menu_status.getCurrentMenuID();

  return _menu_array[current_index]->inputUpDown(updown);
}

int menu_control_t::getChildrenMenuIDList(std::vector<uint16_t>* index_list, uint16_t parent_index)
{
  return getSubMenuIndexList(index_list, _menu_array, parent_index);
}

int menu_control_t::getFocusDisplayNumber(void)
{
  auto level = system_registry->menu_status.getCurrentLevel();
  auto focus_index = system_registry->menu_status.getSelectIndex(level);

  // 常にリスト内の位置 + minValue が表示番号
  // getCurrentMenuID() が現在表示中の親（子リストのオーナー）を指す
  auto parent_index = system_registry->menu_status.getCurrentMenuID();
  std::vector<uint16_t> child_list;
  int child_count = getSubMenuIndexList(&child_list, _menu_array, parent_index);
  int min_value = _menu_array[parent_index]->getMinValue();
  for (int i = 0; i < child_count; ++i) {
    if (child_list[i] == focus_index) {
      return i + min_value;
    }
  }
  // 見つからない場合は先頭扱い
  return min_value;
}

bool menu_control_t::queueFocusSound(void)
{
  auto level = system_registry->menu_status.getCurrentLevel();
  auto focus_index = system_registry->menu_status.getSelectIndex(level);
  return _menu_array[focus_index]->onFocus();
}

#if defined ( M5UNIFIED_PC_BUILD )
// メニューの定義部に間違いがないか確認する関数
// PCビルド時のみ有効
static bool menu_id_check(const menu_item_ptr_array &menu, def::menu_category_t cat)
{
  for (size_t i = 0; menu[i] != nullptr; ++i) {
    if (menu[i]->getCategory() != cat) {
      printf("menu_id_check error: category mismatch at index %zu\n", i);
      fflush(stdout);
      return false;
    }
    if (menu[i]->getMenuID() != i) {
      printf("menu_id_check error: menu ID mismatch at index %zu\n", i);
      fflush(stdout);
      return false;
    }
  }
  return true;
}
#endif

static menu_item_ptr_array getMenuArray(def::menu_category_t category)
{
#if defined ( M5UNIFIED_PC_BUILD )
  assert(menu_id_check(menu_system  , def::menu_category_t::menu_system  ) && "menu_system definition error");
  assert(menu_id_check(menu_part    , def::menu_category_t::menu_part    ) && "menu_part definition error");
  assert(menu_id_check(menu_play_mode , def::menu_category_t::menu_play_mode ) && "menu_play_mode definition error");
  assert(menu_id_check(menu_song_edit , def::menu_category_t::menu_song_edit ) && "menu_song_edit definition error");
  assert(menu_id_check(menu_autosong, def::menu_category_t::menu_autosong) && "menu_autosong definition error");
  assert(menu_id_check(menu_part_quick_edit, def::menu_category_t::menu_part_quick_edit) && "menu_part_quick_edit definition error");
#endif

  switch (category) {
  default:
  case def::menu_category_t::menu_system:  return menu_system;
  case def::menu_category_t::menu_part:    return menu_part;
  case def::menu_category_t::menu_play_mode: return menu_play_mode;
  case def::menu_category_t::menu_song_edit: return menu_song_edit;
  case def::menu_category_t::menu_autosong:return menu_autosong;
  case def::menu_category_t::menu_part_quick_edit: return menu_part_quick_edit;
  }
  return nullptr;
}

//-------------------------------------------------------------------------
