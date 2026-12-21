// Run: c++ -std=c++17 tools/test_input_learn.cpp -o /tmp/test-input-learn && /tmp/test-input-learn
#include "../main/input_learn.hpp"
#include <cassert>
#include <cstdio>

using namespace kanplay_ns;
using phase = input_learn_session_t::phase_t;

int main() {
  input_learn_session_t session;
  for (bool source_first : {false, true}) {
    session.begin(source_first ? phase::waiting_external : phase::waiting_target, 100);
    assert(!(source_first ? session.selectTarget(101) : session.selectSource(101)));
    assert(source_first ? session.selectSource(5099) : session.selectTarget(5099));
    assert(!session.expire(5100)); // A new five-second deadline for the second stage.
    assert(source_first ? session.selectTarget(10098) : session.selectSource(10098));
    assert(session.phase() == phase::complete);
    assert(!session.selectSource(10099) && !session.selectTarget(10099));
    session.cancel();
    assert(session.phase() == phase::idle);
  }
  session.begin(phase::waiting_external, 20);
  assert(!session.selectSource(5020));
  assert(session.phase() == phase::timed_out);
  session.begin(phase::waiting_target, UINT32_MAX - 100);
  assert(!session.expire(4898));
  assert(session.expire(4899));
  session.begin(phase::waiting_external, 0);
  assert(session.selectSource(1));
  assert(session.expire(5001));
  std::puts("PASS both learning orders, stage deadlines, timeout boundary and clock wrap");

  input_learn_note_gate_t gate;
  for (unsigned channel = 0; channel < 16; ++channel) {
    for (unsigned note = 0; note < 128; ++note) {
      const uint8_t on = 0x90 | channel, off = 0x80 | channel;
      assert(!gate.consume(on, note, 100, false));
      assert(gate.consume(on, note, 100, true));
      assert(!gate.consume(0x80 | ((channel + 1) % 16), note, 0, false));
      // A release from a completed/cancelled learning session must be swallowed.
      assert(gate.consume(note % 2 ? on : off, note, 0, false));
      assert(!gate.consume(off, note, 0, false));
      assert(!gate.consume(on, note, 100, false));
    }
  }
  assert(!gate.consume(0xB0, 7, 127, true));
  assert(!gate.consume(0x90, 128, 127, true));
  assert(!gate.consume(0x90, 60, 0, true)); // A release never selects a source.
  std::puts("PASS all 128 notes on 16 channels, NoteOff/velocity-zero and release isolation");
}
