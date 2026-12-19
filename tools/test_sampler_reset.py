"""Exercise reset diagnostics and idle PCM movement without a board."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1] / 'main/sampler'
header = (root / 'sampler_reset.hpp').read_text()
app = (root / 'sampler_app.cpp').read_text()
start = app.index('static size_t compact_sample_assets_now(bool restore_synth_cache)\n{')
code = r'''
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <string>
#define RTC_NOINIT_ATTR
#define CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH 1
#define CONFIG_ESP_COREDUMP_DATA_FORMAT_ELF 1
#define CONFIG_IDF_TARGET_ESP32S3 1
enum esp_reset_reason_t { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW,
  ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP,
  ESP_RST_BROWNOUT, ESP_RST_SDIO, ESP_RST_USB, ESP_RST_JTAG, ESP_RST_EFUSE,
  ESP_RST_PWR_GLITCH, ESP_RST_CPU_LOCKUP };
esp_reset_reason_t reset;
esp_reset_reason_t esp_reset_reason() { return reset; }
void esp_app_get_elf_sha256(char*,size_t) {}
constexpr int ESP_OK = 0;
int valid;
int esp_core_dump_image_check() { return valid; }
struct esp_core_dump_summary_t {
  char app_elf_sha256[65], exc_task[16];
  unsigned exc_pc;
  struct { unsigned exc_cause, exc_vaddr; } ex_info;
  struct { unsigned depth, bt[16]; bool corrupted; } exc_bt_info;
};
int esp_core_dump_get_summary(esp_core_dump_summary_t* s) {
  s->exc_bt_info.depth = 999; s->exc_pc = 0x42001234; return ESP_OK;
}
namespace kanplay_ns {
struct {
  bool mounted = true;
  std::string log;
  bool isMounted() { return mounted; }
  int saveFromMemoryToFile(const char*,const uint8_t* p,size_t size) {
    log.assign((const char*)p,size); return int(size);
  }
} storage_sd;
}
bool loop_service_busy, loop_playing, sample_grid_loop_active_mask, pad_repeat_active_mask, sounding;
bool sampler_cpu_has_active_voice() { return sounding; }
struct { void delay(int) {} } M5;
int sampler_sustain_cache_owner[1];
void apply_synth_tones(bool) {}
struct sampler_pool_t {
  static bool compactionPending() { return true; }
  static size_t compactSparseAssets() { assert(loop_service_busy); return 123; }
};
struct sampler_audio_t { static void clearSynthSustainCache() {} };
''' + header[header.index('namespace sampler_reset {'):] + app[start:app.index('static void service_sample_asset_compaction', start)] + r'''
int main() {
  using namespace sampler_reset;
  auto& sd = kanplay_ns::storage_sd;
  for (auto r : {ESP_RST_POWERON,ESP_RST_SW,ESP_RST_USB,ESP_RST_EXT}) {
    reset = r; phase = checking; begin(); report();
    assert(!interrupted_check && sd.log.empty());
  }
  reset = ESP_RST_PANIC; phase = checking; live.magic = signature; live.ms = 12345;
  begin(); report();
  assert(interrupted_check && saved && sd.log.find("uptime_ms=12345") != std::string::npos);
  assert(sd.log.find("pc=42001234") != std::string::npos);
  reset = ESP_RST_BROWNOUT; begin(); report();
  assert(!interrupted_check && sd.log.find("BROWNOUT") != std::string::npos);
  assert(sd.log.find("pc=") == std::string::npos);
  reset = ESP_RST_TASK_WDT; valid = -1; begin(); report();
  assert(saved && sd.log.find("TASK-WDT") != std::string::npos && sd.log.find("pc=") == std::string::npos);
  phase = reporting; begin(); report(); assert(!saved);
  sd.mounted = false; begin(); report(); assert(!saved);
  for (bool* busy : {&loop_service_busy,&loop_playing,&sample_grid_loop_active_mask,&pad_repeat_active_mask,&sounding}) {
    *busy = true; assert(!compact_sample_assets_now(true)); assert(*busy);
    *busy = false; assert(!loop_service_busy);
  }
  assert(compact_sample_assets_now(true) == 123 && !loop_service_busy);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'test'
    subprocess.run(['c++', '-std=c++17', '-x', 'c++', '-', '-o', exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
