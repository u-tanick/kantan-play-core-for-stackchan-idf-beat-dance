// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <bitset>
#include <cstddef>
#include <cstdint>

namespace kanplay_ns {

enum class input_learn_source_t : uint8_t { none, play_button, section_button, external, midi_note };

// Both applications use the same two-stage Learn session. Either the source
// or the target may be selected first. Every waiting stage gets a fresh timeout.
class input_learn_session_t {
public:
  enum class phase_t : uint8_t { idle, waiting_target, waiting_external, complete, timed_out };
  static constexpr uint32_t timeout_ms = 5000;

  phase_t phase() const { return _phase.load(); }
  void begin(phase_t first, uint32_t now) {
    _first = first;
    _deadline = now + timeout_ms;
    _phase.store(first);
  }
  bool selectSource(uint32_t now) { return select(phase_t::waiting_external, phase_t::waiting_target, now); }
  bool selectTarget(uint32_t now) { return select(phase_t::waiting_target, phase_t::waiting_external, now); }
  bool expire(uint32_t now) {
    auto current = phase();
    if ((current != phase_t::waiting_external && current != phase_t::waiting_target)
     || int32_t(now - _deadline) < 0) { return false; }
    _phase.store(phase_t::timed_out);
    return true;
  }
  void cancel() { _phase.store(phase_t::idle); }

private:
  bool select(phase_t expected, phase_t next, uint32_t now) {
    if (phase() != expected || expire(now)) { return false; }
    _deadline = now + timeout_ms;
    _phase.store(expected == _first ? next : phase_t::complete);
    return true;
  }
  std::atomic<phase_t> _phase { phase_t::idle };
  phase_t _first = phase_t::waiting_external;
  uint32_t _deadline = 0;
};

// Retain consumed Note Ons through the matching Note Off, even after Learn
// finishes. Index by channel as well as note so unrelated releases still pass.
class input_learn_note_gate_t {
public:
  static bool isNoteOn(uint8_t status, uint8_t velocity) {
    return (status & 0xF0) == 0x90 && velocity != 0;
  }
  bool consume(uint8_t status, uint8_t note, uint8_t velocity, bool learning) {
    if (note >= 128 || ((status & 0xE0) != 0x80)) { return false; }
    const std::size_t index = std::size_t(status & 0x0F) * 128 + note;
    if (!isNoteOn(status, velocity)) {
      const bool consumed = _held[index];
      _held.reset(index);
      return consumed;
    }
    if (learning) { _held.set(index); }
    return _held[index];
  }
private:
  std::bitset<16 * 128> _held;
};

} // namespace kanplay_ns
