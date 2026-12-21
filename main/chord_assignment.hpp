// SPDX-License-Identifier: MIT
#pragma once
#include "common_define.hpp"
#include <string>

namespace kanplay_ns::def::ctrl_assign {

// Musical elements are independent of their packed representation in the player.
// A degree may carry both its accidental and its major/minor swap in one byte.
struct chord_assignment_t {
  using commands_t = command::command_param_array_t;
  using cp_t = command::command_param_t;
  enum field_t { root, accidental, swap, modifier, bass, field_count };
  cp_t elements[field_count]{};
  static constexpr int max_elements = 3;

  int size() const {
    int count = 0;
    for (auto cp : elements) { if (cp.command != command::none) { ++count; } }
    return count;
  }

  static const control_assignment_t* entry(cp_t cp) {
    const auto* table = directFunctionTable();
    const int n = get_index_from_command(table, commands_t{cp});
    return n < 0 ? nullptr : table + n;
  }

  bool put(field_t field, cp_t cp) {
    if (elements[field].command != command::none) { return false; }
    elements[field] = cp;
    return true;
  }

  bool decode(const commands_t& cmds) {
    *this = {};
    for (auto cp : cmds.array) {
      switch (cp.command) {
      case command::none: break;
      case command::chord_degree: {
        const degree_param_t d(uint8_t(cp.param));
        if (!d.degree || d.reserve || d.semitone == semitone_nop ||
            !put(root, {command::chord_degree, d.degree})) { return false; }
        if (d.semitone && !put(accidental, {command::chord_semitone, d.semitone})) { return false; }
        if (d.minor_swap && !put(swap, {command::chord_minor_swap, 1})) { return false; }
        break;
      }
      case command::chord_minor_swap: if (!put(swap, cp)) { return false; } break;
      case command::chord_modifier: if (!put(modifier, cp)) { return false; } break;
      case command::chord_semitone: if (!put(accidental, cp)) { return false; } break;
      case command::chord_bass_degree: if (!put(bass, cp)) { return false; } break;
      default: return false;
      }
    }
    return size() > 0 && size() <= max_elements;
  }

  commands_t commands() const {
    commands_t result{};
    int pos = 0;
    auto append = [&](cp_t cp) { if (cp.command != command::none) { result.array[pos++] = cp; } };
    // Set modifiers before sending the degree that triggers the beat.
    if (!elements[root].param) {
      append(elements[accidental]);
      append(elements[swap]);
    }
    append(elements[modifier]);
    append(elements[bass]);
    if (elements[root].param) {
      append({command::chord_degree, make_degree(elements[root].param, elements[swap].param != 0,
                                                 semitone_t(elements[accidental].param))});
    }
    return result;
  }

  std::string label() const {
    std::string result;
    for (auto cp : elements) {
      if (cp.command == command::none) { continue; }
      const auto* atom = entry(cp);
      if (!atom) { return {}; }
      // Catalog labels use spaces for list readability; compact labels fit buttons.
      for (const char* p = atom->text.get(); *p; ++p) { if (*p != ' ') { result += *p; } }
    }
    return result;
  }

  enum class edit_t { replace, add, change, duplicate, full };
  // Fills the preview without altering the stored mapping.
  edit_t combine(const commands_t& current, const commands_t& choice) {
    chord_assignment_t incoming;
    if (!decode(current) || !incoming.decode(choice)) { return edit_t::replace; }
    bool changed = false, conflict = false;
    for (int i = 0; i < field_count; ++i) {
      const auto cp = incoming.elements[i];
      if (cp.command == command::none || elements[i] == cp) { continue; }
      conflict |= elements[i].command != command::none;
      changed = true;
      elements[i] = cp;
    }
    if (!changed) { return edit_t::duplicate; }
    if (size() > max_elements) { return edit_t::full; }
    if (commands() == incoming.commands()) { return edit_t::replace; }
    return conflict ? edit_t::change : edit_t::add;
  }
};

} // namespace kanplay_ns::def::ctrl_assign
