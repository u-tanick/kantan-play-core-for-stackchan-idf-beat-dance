// SPDX-License-Identifier: MIT
#pragma once

#include "../file_manage.hpp"
#include <esp_app_desc.h>
#include <esp_attr.h>
#include <esp_core_dump.h>
#include <esp_system.h>
#include <cstdio>
#include <cstdint>

namespace sampler_reset {
inline const char* reason(esp_reset_reason_t r)
{
  switch (r) {
    case ESP_RST_POWERON: return "POWER";
    case ESP_RST_EXT: return "EXT";
    case ESP_RST_SW: return "SW";
    case ESP_RST_DEEPSLEEP: return "WAKE";
    case ESP_RST_USB: return "USB";
    case ESP_RST_JTAG: return "JTAG";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT-WDT";
    case ESP_RST_TASK_WDT: return "TASK-WDT";
    case ESP_RST_WDT: return "WDT";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_PWR_GLITCH: return "POWER-DIP";
    case ESP_RST_CPU_LOCKUP: return "LOCKUP";
    case ESP_RST_EFUSE: return "EFUSE";
    case ESP_RST_SDIO: return "SDIO";
    default: return "UNKNOWN";
  }
}

inline bool unexpected(esp_reset_reason_t r)
{
  return r != ESP_RST_POWERON && r != ESP_RST_EXT && r != ESP_RST_SW
      && r != ESP_RST_DEEPSLEEP && r != ESP_RST_USB && r != ESP_RST_JTAG;
}

// Only the foreground task writes this record. Never write flash in a panic
// handler or poll the filesystem in the audio/clock tasks.
struct snapshot_t {
  volatile uint32_t magic;
  uint32_t ms, free_bytes, low_bytes, largest, main_stack, ui_stack, clock_stack;
  uint32_t mode, page, section, input, flags;
};
constexpr uint32_t signature = 0x4b535231;
constexpr uint32_t checking = 0x4155544f;
constexpr uint32_t reporting = 0x44494147;
static RTC_NOINIT_ATTR volatile uint32_t phase;
static RTC_NOINIT_ATTR snapshot_t live;
static snapshot_t previous;
static bool interrupted_check, interrupted_report, saved;

inline void begin()
{
  previous = {};
  interrupted_check = interrupted_report = saved = false;
  if (unexpected(esp_reset_reason())) {
    if (live.magic == signature) { previous = live; }
    interrupted_check = phase == checking;
    interrupted_report = phase == reporting;
  }
  phase = 0;
  live = {};
}

inline void report()
{
  const auto r = esp_reset_reason();
  if (!unexpected(r) || interrupted_report) { return; }
  phase = reporting;
  char log[1024];
  char sha[65] = {};
  esp_app_get_elf_sha256(sha, sizeof(sha));
  const auto& s = previous;
  size_t n = 0;
  const auto append = [&](const char* fmt, auto... args) {
    const int count = snprintf(log+n, sizeof(log)-n, fmt, args...);
    if (count > 0) { n += size_t(count) < sizeof(log)-n ? size_t(count) : sizeof(log)-n-1; }
  };
  append(
    "reset=%s (%u) boot_elf=%s auto_update_interrupted=%u\n"
    "snapshot_valid=%u uptime_ms=%u mode=%u page=%u section=%u input=%u flags=%x\n"
    "internal_free=%u minimum=%u largest=%u stack_min_main=%u ui=%u clock=%u\n",
    reason(r), unsigned(r), sha, unsigned(interrupted_check), unsigned(s.magic == signature),
    s.ms, s.mode, s.page, s.section, s.input, s.flags, s.free_bytes, s.low_bytes,
    s.largest, s.main_stack, s.ui_stack, s.clock_stack);
#if CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH && CONFIG_ESP_COREDUMP_DATA_FORMAT_ELF && CONFIG_IDF_TARGET_ESP32S3
  // Flash may still contain a previous crash. Keep its identity separate,
  // never attribute it to a power failure, and leave the raw dump untouched.
  esp_core_dump_summary_t dump = {};
  if ((r == ESP_RST_PANIC || r == ESP_RST_INT_WDT || r == ESP_RST_TASK_WDT || r == ESP_RST_WDT)
      && esp_core_dump_image_check() == ESP_OK && esp_core_dump_get_summary(&dump) == ESP_OK) {
    const auto& bt = dump.exc_bt_info;
    append(
      "last_stored_dump_may_be_older elf=%.*s task=%.16s pc=%08x cause=%u addr=%08x corrupt=%u\nbt=",
      int(sizeof(dump.app_elf_sha256)), reinterpret_cast<const char*>(dump.app_elf_sha256),
      dump.exc_task, dump.exc_pc, dump.ex_info.exc_cause, dump.ex_info.exc_vaddr, unsigned(bt.corrupted));
    for (unsigned i = 0; i < bt.depth && i < sizeof(bt.bt)/sizeof(bt.bt[0]); ++i) {
      append( " %08x", bt.bt[i]);
    }
  }
#endif
  printf("%s\n", log);
  if (kanplay_ns::storage_sd.isMounted() && n > 0) {
    saved = kanplay_ns::storage_sd.saveFromMemoryToFile("/KANTAN_Sampler_reset.txt",
      reinterpret_cast<const uint8_t*>(log), n) == int(n);
  }
  phase = 0;
}
} // namespace sampler_reset
