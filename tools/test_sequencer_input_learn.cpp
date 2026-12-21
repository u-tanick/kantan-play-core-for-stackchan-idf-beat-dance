#include <M5Unified.h>
#include "menu_data.hpp"
#define private public
#include "task_operator.hpp"
#include "task_kantanplay.hpp"
#undef private
#include "task_commander.cpp"
#include <cassert>
#include <cstdio>
#include <map>

using namespace kanplay_ns;

static menu_item_ptr find_source(uint16_t parent, const char* title, bool song, bool in_song = false)
{
  std::vector<uint16_t> children;
  menu_control.getChildrenMenuIDList(&children, parent);
  for (auto id : children) {
    auto item = menu_control.getItemByMenuID(id);
    const bool layer = in_song || strcmp(item->getTitleText(), "Mapping 2(Song)") == 0;
    if (item->getType() == menu_item_type_t::capture_control) {
      if (song == layer && strcmp(title, item->getTitleText()) == 0) { return item; }
    } else if (item->getType() == menu_item_type_t::mt_tree) {
      if (auto result = find_source(id, title, song, layer)) { return result; }
    }
  }
  return nullptr;
}

// Read the numbered choices the player actually sees, independent of the
// catalog ordering used for importing older mappings.
static std::map<std::string, int> readChoices(menu_item_ptr editor)
{
  std::map<std::string, int> choices;
  menu_control.inputUpDown(-1000);
  for (int expected = 1; expected <= 256; ++expected) {
    const char* selected = nullptr;
    for (int row = 1; row <= 3; ++row) {
      const char* line = editor->getSelectorText(row);
      if (*line == '>') { selected = line; break; }
    }
    assert(selected);
    char* label;
    const int number = strtol(selected + 1, &label, 10);
    if (number == expected - 1) { return choices; } // Last row remains selected.
    assert(number == expected && strncmp(label, "  ", 2) == 0);
    assert(choices.emplace(label + 2, number).second);
    menu_control.inputUpDown(1);
  }
  assert(false);
  return choices;
}

static void focusNumber(int n)
{
  for (char digit : std::to_string(n)) { menu_control.inputNumber(digit - '0'); }
}

int main()
{
  system_registry = new system_registry_t;
  system_registry->init();
  system_registry->user_setting.setLanguage(def::lang::language_t::en);
  system_registry->user_setting.setGuideSound(false);
  system_registry->user_setting.setChatteringThreshold(0);
  task_operator_t op;
  registry_t::history_code_t cursor = 0;
  auto drain = [&]() {
    def::command::command_param_t command;
    bool pressed;
    while (system_registry->operator_command.getQueue(&cursor, &command, &pressed)) {
      op.commandProccessor(command, pressed);
    }
  };
  drain();
  for (bool song : {false, true}) {
    menu_control.openMenu(def::menu_category_t::menu_system);
    for (bool midi : {false, true}) {
      auto source = find_source(0, midi ? "MIDI Note" : "Ext Input", song);
      assert(source);
      auto& mapping = midi ? system_registry->control_mapping[song].midinote
                           : system_registry->control_mapping[song].external;
      // Receive each source through the actual external commander / operator queue.
      for (unsigned input = 0; input < (midi ? 128u : 32u); ++input) {
        commander_t external(1, false, 0), physical(1, true, 0);
        external.start(); physical.start();
        source->enter();
        assert(menu_control.isControlCaptureActive());
        if (midi) {
          system_registry->operator_command.addQueue({def::command::control_mapping_midi_input, int(input)});
        } else {
          external.update(uint32_t(1) << input, M5.millis(), &system_registry->command_mapping_external);
        }
        drain();
        assert(!menu_control.isControlCaptureActive() && menu_control.isMappingEditorOpen());
        assert(menu_control.enter());
        assert(strcmp(source->getSelectorText(0), "Operate the unit") == 0);
        const uint8_t control = input % 32 + 1;
        const uint32_t bit = uint32_t(1) << (control - 1);
        system_registry->internal_input.setButtonBitmask(bit);
        physical.update(bit, M5.millis(), &system_registry->command_mapping_current);
        drain();
        const auto assigned = mapping.getCommandParamArray(input);
        assert(assigned.array[0] == def::command::command_param_t(def::command::internal_button, control));
        assert(strcmp(source->getSelectorText(0), "Assigned") == 0);
        assert(!system_registry->chord_play.getChordMinorSwap());
        menu_control.captureInternalControl(control == 32 ? 1 : control + 1);
        assert(mapping.getCommandParamArray(input) == assigned);
        source->exit();
        system_registry->internal_input.setButtonBitmask(0);
        physical.update(0, M5.millis(), &system_registry->command_mapping_current);
        external.update(0, M5.millis(), &system_registry->command_mapping_external);
        drain(); // Releases retain their consumed Learn command after closing.
        assert(!menu_control.isControlCaptureActive());
      }
      const auto previous = mapping.getCommandParamArray(0);
      source->enter();
      menu_control.captureInternalControl(4); // A target cannot be assigned before receiving a source.
      assert(mapping.getCommandParamArray(0) == previous);
      menu_control.captureInput(midi ? input_learn_source_t::external : input_learn_source_t::midi_note, 0);
      assert(strcmp(source->getSelectorText(1), "Waiting for input") == 0);
      M5.delay(5010);
      menu_control.serviceControlCapture();
      assert(strcmp(source->getSelectorText(0), "TIME OUT") == 0);
      menu_control.captureInput(midi ? input_learn_source_t::midi_note : input_learn_source_t::external, 0);
      menu_control.captureInternalControl(4);
      assert(mapping.getCommandParamArray(0) == previous);
      source->exit();
      source->enter();
      menu_control.captureInternalControl(20);
      assert(!menu_control.isControlCaptureActive());
      std::printf("PASS %s %s: every source, 32 targets, release isolation, timeout and cancel\n",
                  song ? "Song" : "Device", midi ? "MIDI" : "Ext");
    }
    for (bool section : {false, true}) {
      auto source = find_source(0, section ? "Section Button" : "Play Button", song);
      assert(source);
      for (unsigned index = 0; index < (section ? 4u : 15u); ++index) {
        commander_t physical(1, true, 0); physical.start();
        source->enter();
        const uint32_t bit = uint32_t(1) << (index + (section ? 15 : 0));
        physical.update(bit, M5.millis(), &system_registry->command_mapping_current);
        drain();
        assert(!menu_control.isControlCaptureActive());
        assert(system_registry->menu_status.getCurrentLevel() == 4);
        assert(strstr(source->getSelectorText(0), section ? "Section Button" : "Play Button"));
        physical.update(0, M5.millis(), &system_registry->command_mapping_current);
        drain();
        auto& localMap = section ? system_registry->control_mapping[song].slot : system_registry->control_mapping[song].internal;
        const auto original = localMap.getCommandParamArray(index);
        // Copy a performance function, rather than storing a reference to a local button.
        assert(menu_control.enter());
        auto expected = system_registry->command_mapping_internal.getCommandParamArray(3);
        menu_control.captureInternalControl(4);
        assert(localMap.getCommandParamArray(index) == expected);
        source->exit();
        localMap.setCommandParamArray(index, original);
        system_registry->updateControlMapping();
      }
      std::printf("PASS %s %s: physical selection, existing action editor and return path\n",
                  song ? "Song" : "Device", section ? "Section" : "Play");
    }
  }
  for (bool song : {false, true}) {
    struct test_source_t {
      const char* title;
      input_learn_source_t kind;
      system_registry_t::reg_command_mapping_t system_registry_t::control_mapping_t::* field;
      uint8_t index;
      def::command::command_param_array_t factory;
    };
    const test_source_t cases[] = {
      {"Play Button", input_learn_source_t::play_button, &system_registry_t::control_mapping_t::internal, 1,
       def::command::command_mapping_chord_play_table[1]},
      {"Section Button", input_learn_source_t::section_button, &system_registry_t::control_mapping_t::slot, 1,
       {def::command::slot_select, 2}},
      {"Ext Input", input_learn_source_t::external, &system_registry_t::control_mapping_t::external, 1,
       def::command::command_mapping_external_table[1]},
      {"MIDI Note", input_learn_source_t::midi_note, &system_registry_t::control_mapping_t::midinote, 57,
       {def::command::chord_minor_swap, 1}},
    };
    for (const auto& c : cases) {
      menu_control.openMenu(def::menu_category_t::menu_system);
      auto editor = find_source(0, c.title, song);
      auto& maps = system_registry->control_mapping[song];
      auto& map = maps.*c.field;
      auto open = [&] { editor->enter(); menu_control.captureInput(c.kind, c.index); };
      open();
      if (!song && c.kind == input_learn_source_t::external) {
        M5.delay(5010);
        menu_control.serviceControlCapture();
        assert(!menu_control.isControlCaptureActive() && menu_control.isMappingEditorOpen());
      }
      // The actual keypad and confirm keys operate the menu without changing the source.
      commander_t keypad(1, true, 0);
      keypad.start();
      for (int key : {2, 10}) {
        keypad.update(1u << (key - 1), M5.millis(), &system_registry->command_mapping_current);
        drain();
        keypad.update(0, M5.millis(), &system_registry->command_mapping_current);
        drain();
      }
      const auto choices = readChoices(editor);
      for (auto label : {"3", "〜", "[ 7 ]", "♭", "♯", "/2♭", "Next Song"}) {
        assert(choices.count(label));
      }
      for (auto label : {"3〜[ 7 ]", "3〜", "2♭", "♭〜[ 7 ]", "5/7", "Section Button 5"}) {
        assert(!choices.count(label));
      }
      const bool local = c.kind == input_learn_source_t::play_button || c.kind == input_learn_source_t::section_button;
      assert(choices.count("Section 1") == local);
      assert(choices.count("Play Button 01") == !local);
      focusNumber(choices.at("Part 4 OFF"));
      menu_control.enter();
      auto assigned = map.getCommandParamArray(c.index);
      assert(assigned == def::command::command_param_array_t(def::command::part_off, 4));
      editor->exit();
      std::vector<uint8_t> data(def::app::max_file_len);
      const auto size = maps.saveJSON(data.data(), data.size());
      maps.reset();
      assert(maps.loadJSON(data.data(), size));
      assert(map.getCommandParamArray(c.index) == assigned);
      open();
      assert(strstr(editor->getSelectorText(0), "Part 4 OFF"));
      menu_control.inputNumber(3);
      menu_control.enter();
      menu_control.enter(); // Cancel is the default.
      assert(map.getCommandParamArray(c.index) == assigned);
      const auto neighbor = map.getCommandParamArray(c.index - 1);
      menu_control.inputNumber(3);
      menu_control.enter();
      menu_control.inputNumber(2);
      menu_control.enter();
      auto reset = map.getCommandParamArray(c.index);
      assert(song ? reset.empty() : reset == c.factory);
      assert(map.getCommandParamArray(c.index - 1) == neighbor);
      editor->exit();
      if (song) {
        open();
        assert(strstr(editor->getSelectorText(0), "Device: "));
        editor->exit();
      }
    }
  }
  std::puts("PASS all sources/layers: direct function, saved mapping, reset confirmation and inheritance");
  menu_control.openMenu(def::menu_category_t::menu_system);
  auto source = find_source(0, "MIDI Note", false);
  const auto previous = system_registry->control_mapping[0].midinote.getCommandParamArray(57);
  source->enter();
  menu_control.captureInput(input_learn_source_t::midi_note, 57);
  assert(menu_control.enter());
  M5.delay(5010);
  menu_control.captureInternalControl(4); // Expire at input time, before the periodic service.
  menu_control.serviceControlCapture();
  assert(strcmp(source->getSelectorText(0), "TIME OUT") == 0);
  assert(system_registry->control_mapping[0].midinote.getCommandParamArray(57) == previous);
  source->exit();
  source->exit();
  source->enter();
  system_registry->runtime_info.setGuiFlag_Menu(false);
  menu_control.serviceControlCapture();
  menu_control.captureInput(input_learn_source_t::midi_note, 57);
  menu_control.captureInternalControl(4);
  assert(!menu_control.isControlCaptureActive());
  assert(system_registry->control_mapping[0].midinote.getCommandParamArray(57) == previous);
  menu_control.openMenu(def::menu_category_t::menu_system);
  source->enter();
  menu_control.captureInput(input_learn_source_t::midi_note, 57);
  assert(menu_control.enter());
  menu_control.captureInternalControl(4);
  system_registry->internal_input.setButtonBitmask(1);
  M5.delay(710);
  menu_control.serviceControlCapture();
  assert(menu_control.isControlCaptureActive());
  system_registry->internal_input.setButtonBitmask(0);
  menu_control.serviceControlCapture();
  assert(!menu_control.isControlCaptureActive());
  std::vector<uint8_t> json(def::app::max_file_len);
  auto& device = system_registry->control_mapping[0];
  const auto length = device.saveJSON(json.data(), json.size());
  assert(length > 0 && length < json.size());
  device.reset(); assert(device.loadJSON(json.data(), length));
  system_registry->control_mapping[1].reset();
  system_registry->updateControlMapping();
  system_registry->runtime_info.setGuiFlag_Menu(false);
  op.changeCommandMapping();
  auto swap = system_registry->command_mapping_midinote.getCommandParamArray(57);
  assert(swap.array[0] == def::command::command_param_t(def::command::internal_button, 4));
  for (auto command : swap.array) {
    if (command.command != def::command::none) { op.commandProccessor(command, true); }
  }
  assert(system_registry->chord_play.getChordMinorSwap());
  for (auto command : swap.array) {
    if (command.command != def::command::none) { op.commandProccessor(command, false); }
  }
  assert(!system_registry->chord_play.getChordMinorSwap());
  std::puts("PASS completion waits for release, .kmap round trip and learned Swap press/release");
  using namespace def::command;
  auto& song = system_registry->control_mapping[1];
  device.midinote.setCommandParamArray(57, {chord_degree, make_degree(2, true)});
  song.midinote.setCommandParamArray(57, {});
  system_registry->updateControlMapping();
  menu_control.openMenu(def::menu_category_t::menu_system);
  source = find_source(0, "MIDI Note", true);
  auto openFunction = [&](const char* jsonname) {
    source->enter();
    menu_control.captureInput(input_learn_source_t::midi_note, 57);
    menu_control.inputNumber(2); menu_control.enter(); // Choose a function.
    const int pos = def::ctrl_assign::get_index_from_jsonname(def::ctrl_assign::directFunctionTable(), jsonname);
    assert(pos >= 0);
    const auto choices = readChoices(source);
    focusNumber(choices.at(def::ctrl_assign::directFunctionTable()[pos].text.get()));
    menu_control.enter();
  };
  // Rebuild the former preset with individual choices and verify that its
  // legacy name still round-trips, even though it is no longer a menu row.
  device.midinote.setCommandParamArray(57, {});
  system_registry->updateControlMapping();
  openFunction("3"); source->exit();
  openFunction("swap"); menu_control.enter(); source->exit();
  openFunction("[7]"); menu_control.enter(); source->exit();
  const command_param_array_t legacy{chord_modifier, KANTANMusic_Modifier_7, chord_degree, make_degree(3,true)};
  assert(song.midinote.getCommandParamArray(57) == legacy);
  auto length3 = song.saveJSON(json.data(),json.size());
  assert(std::string((const char*)json.data(), length3).find("3 swap[7]") != std::string::npos);
  song.reset();
  assert(song.loadJSON(json.data(),length3));
  assert(song.midinote.getCommandParamArray(57) == legacy);
  device.midinote.setCommandParamArray(57, {chord_degree, make_degree(2,true)});
  song.midinote.setCommandParamArray(57, {});
  system_registry->updateControlMapping();
  std::puts("PASS single choices, three-step composition and legacy preset loading");
  openFunction("[7]");
  assert(strstr(source->getSelectorText(1), "Combine  2〜[7]"));
  assert(strstr(source->getSelectorText(2), "Replace  [7]"));
  menu_control.exit(); // Back returns to the chosen function without a write.
  assert(song.midinote.getCommandParamArray(57).empty());
  menu_control.enter(); menu_control.enter();
  source->exit();
  const command_param_array_t combined{chord_modifier, KANTANMusic_Modifier_7, chord_degree, make_degree(2, true)};
  assert(song.midinote.getCommandParamArray(57) == combined);
  assert(device.midinote.getCommandParamArray(57) == command_param_array_t(chord_degree, make_degree(2,true)));
  auto bytes = song.saveJSON(json.data(),json.size());
  song.reset(); assert(song.loadJSON(json.data(),bytes));
  assert(song.midinote.getCommandParamArray(57) == combined);
  openFunction("[M7]");
  assert(strstr(source->getSelectorText(1), "Change element  2〜[M7]"));
  menu_control.enter(); source->exit();
  openFunction("[M7]");
  assert(strstr(source->getSelectorText(1), "Already included"));
  menu_control.inputNumber(2); menu_control.enter(); source->exit();
  assert(song.midinote.getCommandParamArray(57) == command_param_array_t(chord_modifier, KANTANMusic_Modifier_M7));
  song.midinote.setCommandParamArray(57,combined);
  openFunction("sharp");
  assert(strstr(source->getSelectorText(1), "3 elements max"));
  menu_control.enter(); menu_control.exit(); menu_control.exit();
  assert(song.midinote.getCommandParamArray(57) == combined);
  std::puts("PASS composition previews, inherited mapping, back, JSON round trip, conflict, duplicate and capacity");

  device.internal.setCommandParamArray(0, combined);
  system_registry->updateControlMapping();
  system_registry->runtime_info.setGuiFlag_Menu(false);
  op.changeCommandMapping();
  task_kantanplay_t player{};
  commander_t physical(1, true, 0); physical.start();
  for (bool midi : {false, true}) {
    player._player_command_history_code = system_registry->player_command.getHistoryCode();
    auto edge = [&](bool pressed) {
      if (midi) {
        for (const auto cp : system_registry->command_mapping_midinote.getCommandParamArray(57).array) {
          if (cp.command != none) { system_registry->operator_command.addQueue(cp, pressed); }
        }
      } else {
        physical.update(pressed ? 1u : 0u, M5.millis(), &system_registry->command_mapping_current);
      }
      drain();
    };
    edge(true);
    assert(system_registry->chord_play.getChordModifier() == KANTANMusic_Modifier_7);
    assert(player.commandProccessor());
    assert(player._next_option.main_degree == make_degree(2,true));
    assert(player._next_option.getModifier() == KANTANMusic_Modifier_7);
    edge(false);
    assert(system_registry->chord_play.getChordModifier() == KANTANMusic_Modifier_None);
    player.procChordDegree({chord_degree, 3}, true);
    assert(player._next_option.main_degree == make_degree(3));
    assert(player._next_option.getModifier() == KANTANMusic_Modifier_None);
  }
  std::puts("PASS physical and MIDI mapping edges set chord on press and leave next degree unmodified");
}
