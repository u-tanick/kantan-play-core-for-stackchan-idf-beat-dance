#!/usr/bin/env python3
"""Exercise the Sampler's two Pad Label preferences using in-memory LittleFS."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
app = (root / "main/sampler/sampler_app.cpp").read_text()
locale = (root / "main/sampler/sampler_menu_locale.hpp").read_text()


def block(start, end):
    a = app.index(start)
    return app[a:app.index(end, a)]


for menu, part in [("kit", "sample"), ("loop_bgm", "beat")]:
    rows = block(f"menu_{menu}_items[] = {{", "\n};")
    assert '"Pad Label"' in rows and f"menu_value_t::{part}_pad_label" in rows
for en, ja in [("Pad Label", "パッド表示"), ("Wave", "波形"), ("Name", "音源名")]:
    assert f'{{ "{en}", "{ja}" }}' in locale
assert 'return sampler_menu_text(index ? "Name" : "Wave");' in app

settings = block("struct pad_label_settings_t {", "// 内蔵Mic")
storage = block("static void load_sampler_folder_settings(void)\n{", "// Groove values")
setter = block("  case menu_value_t::sample_pad_label:\n  case menu_value_t::beat_pad_label: {", "  case menu_value_t::menu_sound:")
source = r'''
#include <ArduinoJson.h>
#include <cassert>
#include <cstring>
#include <vector>
#include <string>
namespace kp {
struct {
  std::string file;
  bool beginStorage() { return true; }
  int getFileSize(const char*) { return file.size(); }
  int loadFromFileToMemory(const char*, uint8_t* out, size_t size) {
    memcpy(out, file.data(), size);
    return size;
  }
  void saveFromMemoryToFile(const char*, const uint8_t* data, size_t size) {
    file.assign((const char*)data, size);
  }
} storage_littlefs;
}
const char* sampler_folder_settings_path = "prefs";
char sampler_sd_folders[3][80] = {"/sampler/samples", "/sampler/loops", "/sampler/kits"};
bool wifi_auto_update_check, menu_sound_enabled;
enum class performance_page_t { sample, drum };
enum class menu_value_t { sample_pad_label, beat_pad_label };
int invalidated = -1;
void reset_grid_cache(uint8_t page) { invalidated = page; }
''' + settings + storage + r'''
void set_label(menu_value_t value, int index) {
  switch (value) {
''' + setter + r'''
  }
}
int main() {
  assert(!pad_labels.sample_name && pad_labels.beat_name);
  kp::storage_littlefs.file = R"({"menuSound":false,"autoUpdate":true})";
  pad_labels = {true, false};
  load_sampler_folder_settings();
  assert(!pad_labels.sample_name && pad_labels.beat_name);
  for (bool sample : {false, true}) {
    for (bool beat : {false, true}) {
      pad_labels = {!sample, !beat};
      set_label(menu_value_t::sample_pad_label, sample);
      assert(invalidated == 0 && pad_labels.beat_name == !beat);
      set_label(menu_value_t::beat_pad_label, beat);
      assert(invalidated == 1 && pad_labels.sample_name == sample);
      pad_labels = {};
      menu_sound_enabled = true;
      wifi_auto_update_check = false;
      load_sampler_folder_settings();
      assert(pad_labels.sample_name == sample && pad_labels.beat_name == beat);
      assert(!menu_sound_enabled && wifi_auto_update_check);
    }
  }
}
'''
include = next((root / ".pio/libdeps").glob("sampler*/ArduinoJson/src/ArduinoJson.h")).parent
with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "labels"
    subprocess.run(["c++", "-std=c++17", "-I", str(include), "-x", "c++", "-", "-o", str(binary)],
                   input=source, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS: Sample/Beat Pad Label defaults, independent cache updates and four settings round trips")
