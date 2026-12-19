#!/usr/bin/env python3
"""Run the shared MIDI decoder and command table against interrupted input."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
registry = (root / "main/system_registry.hpp").read_text()
mapping = registry[registry.index("struct reg_command_mapping_t :"):registry.index("struct reg_color_setting_t :")]
source = r'''
#include "midi_driver.hpp"
#include <cassert>
#include <random>
using namespace midi_driver;

// Instrument the underlying registry so even a read-only overrun fails.
namespace def { namespace command {
struct command_param_array_t {
    uint32_t raw32_0, raw32_1;
};
}}
struct registry_t {
    enum { DATA_SIZE_32 };
    uint16_t _registry_size;
    uint32_t words[256] = {};
    registry_t(int size, int, int) : _registry_size(size) {}
    uint32_t get32(int i) const { assert(i+4 <= _registry_size); return words[i/4]; }
    void set32(int i, uint32_t v) { assert(i+4 <= _registry_size); words[i/4] = v; }
};
''' + mapping + r'''
int main() {
    for (unsigned count : {12, 128}) {
        reg_command_mapping_t table(count);
        for (unsigned i=0; i<256; ++i) {
            table.setCommandParamArray(i, {i+1,i+2});
        }
        for (unsigned i=0; i<256; ++i) {
            auto entry = table.getCommandParamArray(i);
            assert(entry.raw32_0 == (i<count ? i+1 : 0));
            assert(entry.raw32_1 == (i<count ? i+2 : 0));
        }
    }
    MIDI_Decoder d;
    MIDI_Message m;
    auto expect = [&](unsigned status, std::vector<uint8_t> data) {
        assert(d.popMessage(&m) && m.status == status && m.data == data);
        if (status < 0xf0) assert(m.validChannelData());
    };
    for (unsigned i=0x80; i<=0xff; ++i) {
        uint8_t b = i;
        m.status = 0x90;
        m.data = {b,64}; assert(!m.validChannelData());
        m.data = {64,b}; assert(!m.validChannelData());
        d.clear();
        d.addData({0x90,b,64,0x80,127,0});
        if (i >= 0xf8) {
            expect(b, {});
            // The partial Note On is interrupted by the Note Off.
        } else if (i == 0xf0) expect(b,{64});
        else if (i == 0xf1 || i == 0xf3 || (i >= 0xc0 && i < 0xe0)) expect(b,{64});
        else if (i >= 0xf4) expect(b,{});
        expect(0x80,{127,0});
        assert(!d.popMessage(&m));
    }
    for (unsigned i=0; i<128; ++i) {
        d.clear();
        uint8_t key = i;
        d.addData({0x90,0xff,key,0xf8,127,key,0});
        expect(0xff,{}); expect(0xf8,{});
        expect(0x90,{key,127}); expect(0x90,{key,0});
        assert(!d.popMessage(&m));
    }
    d.clear();
    d.addData({0x90,0xff,64});
    expect(0xff,{}); assert(!d.popMessage(&m));
    d.addData({100,0xf8,65,0xfe,0});
    expect(0x90,{64,100}); expect(0xf8,{}); expect(0xfe,{}); expect(0x90,{65,0});
    d.addData({0xb0,7,0xf8,127,0xf2,1,2,33,44,0xc0,0,127});
    expect(0xf8,{}); expect(0xb0,{7,127}); expect(0xf2,{1,2});
    expect(0xc0,{0}); expect(0xc0,{127});
    d.clear();
    d.addData({7,0xf0,1,0xf8,2});
    expect(0xf8,{}); assert(!d.popMessage(&m));
    d.addData({0xf7}); expect(0xf0,{1,2}); expect(0xf7,{});
    std::mt19937 rng(255);
    for (int i=0; i<20000; ++i) {
        uint8_t buf[17];
        for (auto& b : buf) b = rng();
        size_t n = 1 + rng()%sizeof(buf);
        d.addData(buf,n);
        while (d.popMessage(&m)) {
            assert(m.status >= 0x80);
            if (m.status < 0xf0) assert(m.validChannelData());
            for (auto b : m.data) assert(b < 128);
        }
    }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "midi_receive"
    subprocess.run(["c++", "-std=c++17", "-I", root/"main/midi", root/"main/midi/midi_driver.cpp",
                    "-x", "c++", "-", "-o", exe], input=source, text=True, check=True)
    subprocess.run([exe], check=True, timeout=15, cwd=tmp)
print("PASS: MIDI interleaving, resynchronization, command bounds and 20000 input chunks")
