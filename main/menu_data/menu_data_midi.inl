// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

struct mi_song_tempo_t : public mi_normal_t {
  constexpr mi_song_tempo_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_normal_t { cate, menu_id, level, title }
  {}
protected:
  int getMinValue(void) const override { return def::app::tempo_bpm_min; }
  int getMaxValue(void) const override { return def::app::tempo_bpm_max; }
  // size_t getSelectorCount(void) const override { return def::app::tempo_bpm_max - def::app::tempo_bpm_min + 1; }

  int getValue(void) const override
  {
    return system_registry->song_data.song_info.getTempo();
    // return system_registry->current_slot->slot_info.getTempo();
  }
  bool setValue(int value) const override
  {
    if (mi_normal_t::setValue(value) == false) { return false; }
    system_registry->song_data.song_info.setTempo(value);
/*
    system_registry->current_slot->slot_info.setTempo(value);
    for (int i = 0; i < def::app::max_slot; ++i) {
      system_registry->song_data.slot[i].slot_info.setTempo(value);
    }
*/
    return true;
  }
  const char* getSelectorText(size_t index) const override {
    int tempo = index + getMinValue();
    char buf[16];
    snprintf(buf, sizeof(buf), "%d bpm", tempo);
    _title_text_buffer = buf;
    return _title_text_buffer.c_str();
  }
  const char* getValueText(void) const override
  {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d bpm", getValue());
    _title_text_buffer = buf;
    return _title_text_buffer.c_str();
  }
};

struct mi_song_swing_t : public mi_normal_t {
  constexpr mi_song_swing_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_normal_t { cate, menu_id, level, title }
  {}
protected:
  int getMinValue(void) const override { return def::app::swing_percent_min; }
  int getMaxValue(void) const override { return def::app::swing_percent_max / 10; }

  int getValue(void) const override
  {
    return system_registry->song_data.song_info.getSwing() / 10;
    // return system_registry->current_slot->slot_info.getSwing();
  }
  bool setValue(int value) const override
  {
    if (mi_normal_t::setValue(value) == false) { return false; }
    system_registry->song_data.song_info.setSwing(value * 10);
/*
    system_registry->current_slot->slot_info.setSwing(value);
    for (int i = 0; i < def::app::max_slot; ++i) {
      system_registry->song_data.slot[i].slot_info.setSwing(value);
    }
*/
    return true;
  }
  const char* getSelectorText(size_t index) const override {
    int sw = index * 10;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d %%", sw);
    _title_text_buffer = buf;
    return _title_text_buffer.c_str();
  }
  const char* getValueText(void) const override
  {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d %%", getValue() * 10);
    _title_text_buffer = buf;
    return _title_text_buffer.c_str();
  }
};

struct mi_drum_note_t : public mi_selector_t {
  constexpr mi_drum_note_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title, uint8_t pitch_number )
  : mi_selector_t { cate, menu_id, level, title, &def::midi::drum_note_name_tbl } // 35 = Acoustic Bass Drum, 81 = Open Triangle
  , _pitch_number { pitch_number }
  {}
protected:
  const uint8_t _pitch_number;

  // 設定可能な最小値を取得する
  int getMinValue(void) const override { return def::midi::drum_note_name_min; }

  int getValue(void) const override
  {
    int part_index = system_registry->chord_play.getEditTargetPart();
    return system_registry->current_slot->chord_part_drum[part_index].getDrumNoteNumber(_pitch_number);
  }
  bool queuePreviewNote(int note) const
  {
    if (!system_registry->user_setting.getGuideSound()) { return false; }
    if (note <= 0) { return false; }
    uint8_t param = def::command::sound_effect_t::drum_note_preview_flag | (note & 0x7F);
    system_registry->player_command.addQueue({ def::command::sound_effect, (int)param });
    return true;
  }
  bool onFocus(void) const override
  {
    return queuePreviewNote(getValue());
  }
  bool inputUpDown(int updown) const override
  {
    int current = (_selecting_value >= getMinValue()) ? _selecting_value : getValue();
    bool result = setSelectingValue(current + updown);
    queuePreviewNote(_selecting_value);
    return result;
  }
  bool inputNumber(uint8_t number) const override
  {
    bool result = mi_selector_t::inputNumber(number);
    queuePreviewNote(_selecting_value);
    return result;
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    int part_index = system_registry->chord_play.getEditTargetPart();
    system_registry->current_slot->chord_part_drum[part_index].setDrumNoteNumber(_pitch_number, value);
    queuePreviewNote(value);
    return true;
  }
};

struct mi_cmap_copy_t : public mi_cancel_exec_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Cancel", "キャンセル" },
    { "Copy",   "コピー"   },
  }};

public:
  constexpr mi_cmap_copy_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title, def::mapping::target_t map_target )
  : mi_cancel_exec_t { cate, menu_id, level, title, &name_array }
  , _map_target { map_target }
  {
  }

  const char* getValueText(void) const override { return "..."; }
  int getValue(void) const override { return getMinValue(); }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    if (value == 1) {
      auto dst_mapping = &system_registry->control_mapping[(int)_map_target];
      auto src_mapping = &system_registry->control_mapping[1-(int)_map_target];
      dst_mapping->internal.assign(src_mapping->internal);
      dst_mapping->external.assign(src_mapping->external);
      dst_mapping->midinote.assign(src_mapping->midinote);

      system_registry->popup_notify.setPopup(true, def::notify_type_t::NOTIFY_COPY_CONTROL_MAPPING);
      system_registry->updateControlMapping();
    }
    return true;
  }

  void onExecute(void) const override { queueExecuteSound(54); } // Tambourine (Copy)

protected:
  const def::mapping::target_t _map_target;
};

struct mi_cmap_reset_default_t : public mi_cancel_exec_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Cancel", "キャンセル" },
    { "Reset",  "リセット"  },
  }};

public:
  constexpr mi_cmap_reset_default_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_cancel_exec_t { cate, menu_id, level, title, &name_array }
  {
  }

  const char* getValueText(void) const override { return "..."; }
  int getValue(void) const override { return getMinValue(); }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    if (value == 1) {
      // Mapping 1 (Device) を工場出荷時の既定値に戻す
      system_registry->resetDeviceMapping();
      system_registry->popup_notify.setPopup(true, def::notify_type_t::NOTIFY_RESET_CONTROL_MAPPING);
      system_registry->updateControlMapping();
    }
    return true;
  }
};

struct mi_cmap_delete_t : public mi_cancel_exec_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Cancel", "キャンセル" },
    { "Delete", "削除"   },
  }};

public:
  constexpr mi_cmap_delete_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title, def::mapping::target_t map_target )
  : mi_cancel_exec_t { cate, menu_id, level, title, &name_array }
  , _map_target { map_target }
  {
  }

  const char* getValueText(void) const override { return "..."; }
  int getValue(void) const override { return getMinValue(); }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    if (value == 1) {
      auto dst_mapping = &system_registry->control_mapping[(int)_map_target];
      dst_mapping->reset();
      system_registry->popup_notify.setPopup(true, def::notify_type_t::NOTIFY_DELETE_CONTROL_MAPPING);
    }
    return true;
  }

protected:
  const def::mapping::target_t _map_target;
};

// Keep legacy names in the storage catalog. The menu uses only elementary
// actions, first musical functions, then individual hardware controls.
struct mapping_choice_list_t {
  uint16_t indices[sizeof(def::ctrl_assign::external_table) / sizeof(def::ctrl_assign::external_table[0])]{};
  int direct_count = 0;
  int count = 0;

  constexpr mapping_choice_list_t() {
    using namespace def::ctrl_assign;
    const auto* direct = directFunctionTable();
    for (auto p = direct; p->jsonname != nullptr; ++p) { append(*p); }
    direct_count = count;
    for (auto p = external_table; p != direct; ++p) { append(*p); }
  }
private:
  constexpr void append(const def::ctrl_assign::control_assignment_t& entry) {
    const auto& actions = entry.command.array;
    for (size_t i = 1; i < sizeof(actions) / sizeof(actions[0]); ++i) {
      if (actions[i].command != def::command::none) { return; }
    }
    // A degree can encode Swap and/or an accidental in a single command.
    if (actions[0].command == def::command::chord_degree && actions[0].getParam() > 7) { return; }
    indices[count++] = &entry - def::ctrl_assign::external_table;
  }
};
static constexpr mapping_choice_list_t mapping_choices{};

struct mi_input_learn_t : public menu_item_t {
  using source_t = input_learn_source_t;
  using command_t = def::command::command_param_array_t;
  using entry_t = def::ctrl_assign::control_assignment_t;
  using phase_t = input_learn_session_t::phase_t;
  using chord_t = def::ctrl_assign::chord_assignment_t;
  using edit_t = chord_t::edit_t;
  enum class page_t : uint8_t { source, options, physical, functions, compose, reset, done };

  constexpr mi_input_learn_t(def::menu_category_t cate, uint16_t id, uint8_t level,
                             const localize_text_t& title, source_t source, def::mapping::target_t layer)
    : menu_item_t{cate, id, level, title}, _source(source), _layer(layer) {}

  menu_item_type_t getType() const override { return menu_item_type_t::capture_control; }
  bool isDynamic() const override { return true; }
  const char* getValueText() const override { return localize_text_t{"Learn", "操作して割り当て"}.get(); }

  bool enter() const override {
    menu_item_t::enter();
    _index = 0;
    _page = page_t::source;
    _session.begin(phase_t::waiting_external, M5.millis());
    _notice_until = 0;
    _control_capture_item = this;
    _mapping_editor_open = true;
    _control_capture_active = true;
    return true;
  }
  bool exit() const override {
    if (_page == page_t::compose) {
      _cursor = _function_index.load();
      _input_number_result = 0;
      _page = page_t::functions;
      return true;
    }
    if (_page == page_t::functions || _page == page_t::reset || _page == page_t::physical) {
      options();
      return true;
    }
    _control_capture_active = false;
    _mapping_editor_open = false;
    _control_capture_item = nullptr;
    _session.cancel();
    return menu_item_t::exit();
  }
  bool inputUpDown(int delta) const override {
    const int count = choiceCount();
    if (!count) { return false; }
    _input_number_result = 0;
    _cursor = std::max(0, std::min(count - 1, int(_cursor) + delta));
    return true;
  }
  bool inputNumber(uint8_t number) const override {
    const int count = choiceCount();
    if (!count) { return false; }
    int next = _input_number_result * 10 + number;
    if (next > count) { next = number; }
    _input_number_result = next;
    if (next < 1 || next > count) { return false; }
    _cursor = next - 1;
    return true;
  }
  bool execute() const override {
    const int selected = _cursor;
    _input_number_result = 0;
    switch (_page.load()) {
    case page_t::options:
      if (selected == 0) {
        _page = page_t::physical;
        _session.begin(phase_t::waiting_target, M5.millis());
        _control_capture_active = true;
      } else if (selected == 1) {
        const auto current = effective();
        int pos = 0;
        while (pos < functionCount() && !(function(pos).command == current)) { ++pos; }
        _cursor = pos < functionCount() ? pos : 0;
        _page = page_t::functions;
      } else {
        _cursor = 0; // Cancel is the first choice.
        _page = page_t::reset;
      }
      return true;
    case page_t::functions: {
      if (selected >= functionCount()) { return false; }
      const auto choice = function(selected).command;
      chord_t chord;
      if (chord.combine(effective(), choice) == edit_t::replace) { save(choice); }
      else {
        _function_index = selected;
        _cursor = 0;
        _page = page_t::compose;
      }
      return true;
    }
    case page_t::compose: {
      const auto choice = function(_function_index).command;
      chord_t chord;
      const auto edit = chord.combine(effective(), choice);
      if (selected) { save(choice); }
      else if (edit == edit_t::add || edit == edit_t::change) { save(chord.commands()); }
      else { exit(); }
      return true;
    }
    case page_t::reset:
      if (selected) { save(isSong() ? command_t{} : factory()); }
      else { options(); }
      return true;
    default: return false;
    }
  }
  void captureInput(source_t source, uint8_t index) const override {
    if (_page != page_t::source || source != _source || index >= mapping(layer()).getButtonCount()
        || !_session.selectSource(M5.millis())) { return; }
    _index = index;
    options();
  }
  bool captureInternalControl(uint8_t control) const override {
    if (!control || control > def::hw::max_button_mask) { return false; }
    const int button = control - 1;
    if (_page == page_t::source) {
      if (control == 20) { exit(); }
      else if (button < def::hw::max_main_button) { captureInput(source_t::play_button, button); }
      else if (button < def::hw::max_main_button + def::hw::max_slot_button) {
        captureInput(source_t::section_button, button - def::hw::max_main_button);
      }
      return true;
    }
    if (_page != page_t::physical || _session.expire(M5.millis()) || _session.phase() != phase_t::waiting_target) { return false; }
    if (!local()) { save({def::command::internal_button, control}); }
    else if (button < def::hw::max_main_button) {
      save(system_registry->command_mapping_internal.getCommandParamArray(button));
    } else if (button < def::hw::max_main_button + def::hw::max_slot_button) {
      save(system_registry->command_mapping_slot.getCommandParamArray(button - def::hw::max_main_button));
    } else { return false; }
    return true;
  }
  void serviceControlCapture() const override {
    const uint32_t now = M5.millis();
    _session.expire(now);
    if (_page != page_t::done && _session.phase() != phase_t::timed_out) { return; }
    if (!_notice_until) { _notice_until = now + 700; }
    if (int32_t(now - _notice_until) >= 0 && !system_registry->internal_input.getButtonBitmask()) {
      exit();
    }
  }
  size_t getSelectorCount() const override { return 4; }
  const char* getSelectorText(size_t row) const override {
    const auto page = _page.load();
    if (_session.phase() == phase_t::timed_out) { return row == 0 ? "TIME OUT" : ""; }
    if (page == page_t::source) {
      if (row == 1) { return localize_text_t{"Waiting for input","入力待ち"}.get(); }
      if (row == 2) { return localize_text_t{"Side L: Cancel","左サイドでキャンセル"}.get(); }
      if (row == 3) { return localize_text_t{"5 sec timeout","5秒でキャンセル"}.get(); }
      return sourcePrompt();
    }
    if (page == page_t::done || page == page_t::physical) {
      if (!row) { return page == page_t::done ? localize_text_t{"Assigned","設定しました"}.get()
                                              : localize_text_t{"Operate the unit","本体を操作してください"}.get(); }
      if (row == 1) { return sourceName(); }
      if (row == 2) {
        if (page == page_t::done) { return effectiveName(); }
        return local() ? localize_text_t{"Play / Section button","プレイ／セクションボタン"}.get()
                       : localize_text_t{"Button / Lever / Dial","ボタン・レバー・ダイヤル"}.get();
      }
      return page == page_t::done ? localize_text_t{"Release to return","手を離すと戻ります"}.get()
                                  : localize_text_t{"5 sec to go back","5秒で戻ります"}.get();
    }
    if (page == page_t::compose) { return composeRow(row); }
    if (!row) {
      if (page == page_t::reset) { return resetLabel(); }
      snprintf(_line, sizeof(_line), "%s  %s%s", sourceName(),
               isSong() && mapping(layer()).getCommandParamArray(_index).empty()
                 ? localize_text_t{"Device: ","本体: "}.get() : "", effectiveName());
      return _line;
    }
    const int cursor = _cursor;
    const int item = cursor / 3 * 3 + int(row) - 1;
    if (item >= countFor(page)) { return ""; }
    const char* label;
    if (page == page_t::functions) { label = function(item).text.get(); }
    else if (page == page_t::reset) {
      label = item ? resetLabel() : localize_text_t{"Cancel","キャンセル"}.get();
    } else {
      static constexpr localize_text_t labels[] = {{"Use a control","本体操作から選ぶ"},
                                                   {"Choose a function","機能一覧から選ぶ"}};
      label = item == 2 ? resetLabel() : labels[item].get();
    }
    snprintf(_line, sizeof(_line), "%s%d  %s", item == cursor ? "> " : "  ", item + 1, label);
    return _line;
  }

private:
  const source_t _source;
  const def::mapping::target_t _layer;
  mutable input_learn_session_t _session;
  mutable std::atomic<page_t> _page{page_t::source};
  mutable std::atomic<int> _cursor{0}, _function_index{0};
  mutable std::atomic<uint8_t> _index{0};
  mutable uint32_t _notice_until = 0;
  mutable char _line[128]{}, _source_name[32]{};

  bool local() const { return _source == source_t::play_button || _source == source_t::section_button; }
  bool isSong() const { return _layer == def::mapping::target_t::song; }
  int layer() const { return static_cast<int>(_layer); }
  system_registry_t::reg_command_mapping_t& mapping(int n) const {
    auto& maps = system_registry->control_mapping[n];
    switch (_source) {
    case source_t::play_button: return maps.internal;
    case source_t::section_button: return maps.slot;
    case source_t::external: return maps.external;
    default: return maps.midinote;
    }
  }
  command_t effective() const {
    auto cmd = mapping(layer()).getCommandParamArray(_index);
    if (isSong() && cmd.empty()) { return mapping(0).getCommandParamArray(_index); }
    return cmd;
  }
  command_t factory() const {
    switch (_source) {
    case source_t::play_button: return def::command::command_mapping_chord_play_table[_index];
    case source_t::section_button: return {def::command::slot_select, int(_index) + 1};
    case source_t::external: return def::command::command_mapping_external_table[_index];
    default: return system_registry_t::defaultMidiMapping(_index);
    }
  }
  const char* resetLabel() const {
    return isSong() ? localize_text_t{"Use device setting","本体設定に戻す"}.get()
                    : localize_text_t{"Restore default","初期値に戻す"}.get();
  }
  const char* effectiveName() const {
    const auto cmd = effective();
    if (cmd.empty()) { return localize_text_t{"Unassigned","未割り当て"}.get(); }
    for (auto catalog : {+def::ctrl_assign::external_table, +def::ctrl_assign::playbutton_table}) {
      const int pos = def::ctrl_assign::get_index_from_command(catalog, cmd);
      if (pos >= 0) { return catalog[pos].text.get(); }
    }
    chord_t chord;
    if (chord.decode(cmd)) {
      snprintf(_chord_name, sizeof(_chord_name), "%s", chord.label().c_str());
      return _chord_name;
    }
    return localize_text_t{"Custom","カスタム"}.get();
  }
  mutable char _chord_name[48]{};
  const char* composeRow(size_t row) const {
    const auto choice = function(_function_index).command;
    chord_t merged, incoming;
    const auto edit = merged.combine(effective(), choice);
    incoming.decode(choice);
    if (row == 0) {
      snprintf(_line, sizeof(_line), "%s  %s", sourceName(), effectiveName());
      return _line;
    }
    if (row == 3) { return localize_text_t{"Back: function list", "戻る：機能一覧"}.get(); }
    std::string label;
    if (row == 2) { label = localize_text_t{"Replace", "全体を置き換える"}.get(); label += "  " + incoming.label(); }
    else if (edit == edit_t::duplicate) { label = localize_text_t{"Already included (back)", "追加済み（戻る）"}.get(); }
    else if (edit == edit_t::full) { label = localize_text_t{"3 elements max (back)", "3要素まで（戻る）"}.get(); }
    else {
      label = edit == edit_t::change ? localize_text_t{"Change element", "要素を変更"}.get()
                                     : localize_text_t{"Combine", "重ねる"}.get();
      label += "  " + merged.label();
    }
    snprintf(_line, sizeof(_line), "%s%u  %s", int(row) == _cursor + 1 ? "> " : "  ", unsigned(row), label.c_str());
    return _line;
  }
  const char* sourceName() const {
    snprintf(_source_name, sizeof(_source_name), "%s %d", getTitleText(), int(_index) + (_source != source_t::midi_note));
    return _source_name;
  }
  const char* sourcePrompt() const {
    switch (_source) {
    case source_t::play_button: return localize_text_t{"Press a play button","プレイボタンを押してください"}.get();
    case source_t::section_button: return localize_text_t{"Press a section button","セクションボタンを押してください"}.get();
    case source_t::external: return localize_text_t{"Press external button","外部ボタンを押してください"}.get();
    default: return localize_text_t{"Play a MIDI note","MIDIノートを入力してください"}.get();
    }
  }
  int functionCount() const {
    return local() ? mapping_choices.direct_count + system_registry->song_data.song_info.getNumSlot()
                   : mapping_choices.count;
  }
  const entry_t& function(int n) const {
    if (local() && n >= mapping_choices.direct_count) {
      return def::ctrl_assign::playbutton_table[def::ctrl_assign::playbutton_slot_start_index + n - mapping_choices.direct_count];
    }
    return def::ctrl_assign::external_table[mapping_choices.indices[n]];
  }
  int countFor(page_t page) const {
    if (page == page_t::functions) { return functionCount(); }
    if (page == page_t::options) { return 3; }
    return page == page_t::reset || page == page_t::compose ? 2 : 0;
  }
  int choiceCount() const { return countFor(_page.load()); }
  void options() const {
    _session.cancel();
    _notice_until = 0;
    _control_capture_active = false;
    _cursor = 0;
    _input_number_result = 0;
    _page = page_t::options;
  }
  void save(command_t cmd) const {
    mapping(layer()).setCommandParamArray(_index, cmd);
    system_registry->updateControlMapping();
    system_registry->checkSongModified();
    _session.cancel();
    _page = page_t::done;
    _notice_until = M5.millis() + 700;
    _control_capture_active = true;
    queueExecuteSound(54);
  }
};

struct mi_midi_selector_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 4, (const localize_text_t[]){
    { "Off",      "オフ" },
    { "Output",   "出力" },
    { "Input",    "入力" },
    { "In + Out", "入出力" },
  }};

public:
  constexpr mi_midi_selector_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
};

// Sampler's stable External Device model: one main input owns the radio/USB
// role at a time. A clean restart avoids rebuilding ESP USB Host, TinyUSB
// Device or BLE while another role still owns controller resources.
struct mi_external_input_source_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 5, (const localize_text_t[]){
    { "Off",                 "オフ" },
    { "USB MIDI Device", "USB MIDI機器" },
    { "USB MIDI PC",     "USB MIDI PC" },
    { "BLE MIDI",            nullptr },
    { "UART MIDI (Port C)",  "UART MIDI (ポートC)" },
  }};

public:
  constexpr mi_external_input_source_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}

  int getValue(void) const override {
    return getMinValue() + system_registry->midi_port_setting.getExternalInputSource();
  }
  bool isDynamic(void) const override { return true; }
  const char* getSelectorText(size_t index) const override {
    if (_save_failed && index == size_t(_selecting_value - getMinValue())) {
      return localize_text_t{"Save failed / Retry", "保存失敗 / 再試行"}.get();
    }
    return mi_selector_t::getSelectorText(index);
  }
  bool enter(void) const override {
    _save_failed = false;
    return mi_selector_t::enter();
  }
  mutable bool _save_failed = false;

  bool execute(void) const override {
    const auto next = static_cast<def::command::external_input_source_t>(
        _selecting_value - getMinValue());
    if (next == system_registry->midi_port_setting.getExternalInputSource()
     && !task_midi_t::isBLESuspendedForWiFi()) {
      return true;
    }
    // Sampler と同じく、選択の確定をそのまま適用操作とする。再起動中は
    // 全画面の進行表示が入力を遮断し、安全な保存とUSBロール切替を案内する。
    _save_failed = !sequencer_external::changeSource(next);
    return false;
  }
};

struct mi_input_status_t : public mi_tree_t {
  using mi_tree_t::mi_tree_t;
  bool isDynamic(void) const override { return true; }
  size_t getSelectorCount(void) const override { return 0; }
  const char* getValueText(void) const override {
    _title_text_buffer = sequencer_external::inputStatusText();
    return _title_text_buffer.c_str();
  }
  bool enter(void) const override { return false; }
};

struct mi_ble_connection_t : public mi_tree_t {
  using mi_tree_t::mi_tree_t;
  bool isDynamic(void) const override { return true; }
  bool isVisible(void) const override {
    return system_registry->midi_port_setting.getExternalInputSource() == def::command::external_input_ble_midi;
  }
  const char* getValueText(void) const override {
    _title_text_buffer = sequencer_external::statusText(); return _title_text_buffer.c_str();
  }
};

struct mi_ble_scan_t : public mi_normal_t {
  using mi_normal_t::mi_normal_t;
  bool isDynamic(void) const override { return true; }
  size_t getSelectorCount(void) const override { return sequencer_external::rowCount(); }
  int getSelectingValue(void) const override {
    // Async completion may shrink a 12-device list to one status row.
    return std::max(getMinValue(), std::min(_selecting_value, getMaxValue()));
  }
  const char* getSelectorText(size_t index) const override {
    _title_text_buffer = sequencer_external::rowText(index); return _title_text_buffer.c_str();
  }
  bool enter(void) const override {
    sequencer_external::beginScan(); return mi_normal_t::enter();
  }
  bool execute(void) const override {
    _selecting_value = sequencer_external::select(_selecting_value - getMinValue()) + getMinValue();
    return false;
  }
  bool exit(void) const override {
    if (!sequencer_external::back()) { _selecting_value = getMinValue(); return true; }
    return mi_normal_t::exit();
  }
};

struct mi_ble_action_t : public mi_cancel_exec_t {
  constexpr mi_ble_action_t(def::menu_category_t cate, uint16_t id, uint8_t level, const localize_text_t& title, bool reset)
    : mi_cancel_exec_t{cate, id, level, title, &names}, _reset(reset) {}
  static constexpr const localize_text_array_t names = {2, (const localize_text_t[]){
    {"Cancel", "キャンセル"}, {"Execute", "実行"}
  }};
  const bool _reset;
  bool isDynamic(void) const override { return true; }
  const char* getSelectorText(size_t index) const override {
    if (index == 0) { return names.at(0)->get(); }
    if (_reset && !_done) { return localize_text_t{"Reset & Restart", "接続をリセットして再起動"}.get(); }
    _title_text_buffer = sequencer_external::rowText(0);
    // The action label remains descriptive until the operation succeeds.
    return _done ? _title_text_buffer.c_str() : localize_text_t{"Forget Device", "接続先を解除"}.get();
  }
  bool enter(void) const override { _done = false; return mi_cancel_exec_t::enter(); }
  bool execute(void) const override {
    if (_selecting_value == getMinValue()) { return exit(); }
    return mi_cancel_exec_t::execute();
  }
  bool setValue(int value) const override {
    if (value == getMinValue()) { return true; }
    if (value != getMinValue() + 1) { return false; }
    _done = true;
    return _reset ? sequencer_external::restartConnection() : sequencer_external::forgetDevice();
  }
  mutable bool _done = false;
};

struct mi_device_info_t : public mi_normal_t {
  using mi_normal_t::mi_normal_t;
  bool isDynamic(void) const override { return true; }
  size_t getSelectorCount(void) const override { return 6; }
  const char* getSelectorText(size_t index) const override {
    _title_text_buffer = sequencer_external::deviceInfo(index); return _title_text_buffer.c_str();
  }
  bool execute(void) const override { return false; }
};

// Sequencer has two mapping layers (device/song), unlike Sampler's Learn list.
// Offer the shared entry point without losing its existing mapping semantics.
struct mi_input_assign_link_t : public mi_normal_t {
  using mi_normal_t::mi_normal_t;
  size_t getSelectorCount(void) const override { return 1; }
  const char* getSelectorText(size_t) const override { return localize_text_t{"Open Control Mapping", "操作マッピングを開く"}.get(); }
  bool enter(void) const override {
    auto array = getMenuArray(_category);
    for (size_t i = 1; array[i]; ++i) {
      if (strcmp(array[i]->getTitleText(), localize_text_t{"Control Mapping", "操作マッピング"}.get()) == 0) {
        auto parent = getParentIndex(array, i);
        array[parent]->enter(); return array[i]->enter();
      }
    }
    return false;
  }
};

struct mi_portc_midi_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Off", "オフ" }, { "On", "オン" },
  }};
public:
  constexpr mi_portc_midi_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + bool(system_registry->midi_port_setting.getPortCMIDI() & def::command::midi_output);
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    const bool output = value != getMinValue();
    const bool input = system_registry->midi_port_setting.getExternalInputSource()
                    == def::command::external_input_uart_midi;
    system_registry->midi_port_setting.setPortCMIDI(static_cast<def::command::ex_midi_mode_t>(
        (output ? def::command::midi_output : 0) | (input ? def::command::midi_input : 0)));
    return true;
  }
};

struct mi_ble_midi_t : public mi_midi_selector_t {
  constexpr mi_ble_midi_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_midi_selector_t { cate, menu_id, level, title } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getBLEMIDI();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setBLEMIDI( static_cast<def::command::ex_midi_mode_t>(value));
    return true;
  }
};

struct mi_usb_midi_t : public mi_midi_selector_t {
  constexpr mi_usb_midi_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_midi_selector_t { cate, menu_id, level, title } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getUSBMIDI();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setUSBMIDI( static_cast<def::command::ex_midi_mode_t>(value));
    return true;
  }
};

struct mi_usb_mode_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Host",            "ホスト" },
    { "Device (to PC)" , "デバイス(→PC)"   },
  }};

public:
  constexpr mi_usb_mode_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getUSBMode();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setUSBMode( static_cast<def::command::usb_mode_t>(value));
    return true;
  }
};

struct mi_usb_power_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Off", "給電しない" },
    { "On" , "給電する"   },
  }};

public:
  constexpr mi_usb_power_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getUSBPowerEnabled();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setUSBPowerEnabled( static_cast<bool>(value));
    return true;
  }
  void onExecute(void) const override
  {
    bool is_on = (_selecting_value > getMinValue()); // 1=OFF, 2=ON
    queueExecuteSound(is_on ? 56 : 35); // ON: Cowbell, OFF: Acoustic Bass Drum
  }
};

struct mi_iclink_port_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 3, (const localize_text_t[]){
    { "Off",   "オフ" },
    { "BLE", nullptr },
    { "USB", nullptr },
  }};

public:
  constexpr mi_iclink_port_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override {
    return getMinValue() + system_registry->midi_port_setting.getInstaChordLinkPort();
  }
  const char* getSelectorText(size_t index) const override {
    auto source = system_registry->midi_port_setting.getExternalInputSource();
    if (index == 1 && source != def::command::external_input_ble_midi) {
      return localize_text_t{"Select BLE MIDI first", "入力ソースをBLE MIDIにして下さい"}.get();
    }
    if (index == 1 && task_midi_t::isBLESuspendedForWiFi()) {
      return localize_text_t{"Restart to use BLE", "BLEを使うには再起動して下さい"}.get();
    }
    if (index == 2 && source != def::command::external_input_usb_midi_host) {
      return localize_text_t{"Select USB MIDI Device first", "入力ソースをUSB MIDI機器にして下さい"}.get();
    }
    return mi_selector_t::getSelectorText(index);
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    const auto source = system_registry->midi_port_setting.getExternalInputSource();
    if (value == def::command::iclp_ble && (source != def::command::external_input_ble_midi
        || task_midi_t::isBLESuspendedForWiFi())) { return false; }
    if (value == def::command::iclp_usb && source != def::command::external_input_usb_midi_host) { return false; }
    system_registry->midi_port_setting.setInstaChordLinkPort( static_cast<def::command::instachord_link_port_t>(value));
    return true;
  }
};

struct mi_iclink_dev_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { def::app::firmware_display_name, def::app::firmware_display_name },
    { "InstaChord",  "インスタコード"},
  }};

public:
  constexpr mi_iclink_dev_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getInstaChordLinkDev();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setInstaChordLinkDev( static_cast<def::command::instachord_link_dev_t>(value));
    return true;
  }
};

struct mi_iclink_style_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Button", "ボタン" },
    { "Pad",  "パッド"},
  }};

public:
  constexpr mi_iclink_style_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->midi_port_setting.getInstaChordLinkStyle();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->midi_port_setting.setInstaChordLinkStyle( static_cast<def::command::instachord_link_style_t>(value));
    return true;
  }
};

struct mi_song_part_operation_t : public mi_selector_t {
protected:
  static constexpr const localize_text_array_t name_array = { 2, (const localize_text_t[]){
    { "Auto",   "自動" },
    { "Manual", "手動" },
  }};

public:
  constexpr mi_song_part_operation_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_selector_t { cate, menu_id, level, title, &name_array } {}
  int getValue(void) const override
  {
    return getMinValue() + system_registry->runtime_info.getSongPartOperation();
  }
  bool setValue(int value) const override
  {
    if (mi_selector_t::setValue(value) == false) { return false; }
    value -= getMinValue();
    system_registry->runtime_info.setSongPartOperation((def::play::song_part_operation_t)value);
    return true;
  }
};

struct mi_back_to_freeplay_t : public mi_normal_t {
  constexpr mi_back_to_freeplay_t( def::menu_category_t cate, uint16_t menu_id, uint8_t level, const localize_text_t& title )
  : mi_normal_t { cate, menu_id, level, title } {}

  menu_item_type_t getType(void) const override { return menu_item_type_t::mt_tree; }

  bool enter(void) const override {
    // フリープレイに切り替える
    system_registry->operator_command.addQueue({ def::command::play_mode_set, def::playmode::pm_free_play });
    // メニューを閉じる
    system_registry->operator_command.addQueue({ def::command::menu_function, def::command::mf_exit });
    return false;
  }
};
