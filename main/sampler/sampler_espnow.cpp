// SPDX-License-Identifier: MIT
#if defined(KANPLAY_SAMPLER)

#include "sampler_espnow.hpp"
#include "sampler_audio.hpp"
#include "../task_wifi.hpp"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#if !defined(M5UNIFIED_PC_BUILD)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_mac.h>
#include <esp_log.h>
#endif

namespace sampler_ns {
namespace espnow {

namespace {

static uint8_t s_channel = 1;
static volatile bool s_ready = false;
static volatile bool s_suspended_for_wifi = false;
static uint32_t s_resume_not_before_ms = 0;
static uint16_t s_seq_num = 0;

static uint32_t s_last_env_ms = 0;
static uint32_t s_last_heartbeat_ms = 0;
static uint32_t s_last_tx_log_ms = 0;
static uint32_t s_last_scratch_tx_ms = 0;
static bool s_last_scratch_active = false;
static uint8_t s_last_scratch_val = 128;
static uint32_t s_last_gater_param_tx_ms = 0;
static bool s_last_gater_active = false;
static uint32_t s_last_speed_tx_ms = 0;
static bool s_last_speed_active = false;
static uint8_t s_last_speed_val = 128;
static uint32_t s_tx_ok_count = 0;
static uint32_t s_tx_fail_count = 0;

#if !defined(M5UNIFIED_PC_BUILD)
static QueueHandle_t s_tx_queue = nullptr;
static SemaphoreHandle_t s_radio_mutex = nullptr;
static TaskHandle_t s_tx_task = nullptr;
static const uint8_t s_broadcast_mac[ESP_NOW_ETH_ALEN] = {
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
#endif

static uint8_t classify_drum_part(uint8_t pad, uint8_t* motion_out, uint8_t* led_out, uint8_t* color_out)
{
  // Matches sampler_app.cpp beat_midi_note_map[12]:
  // 0:Kick, 1:Snare, 2:Rim, 3:Clap, 4..6:Tom L/M/H, 7:HatC, 8:Shaker, 9:Crash, 10:Ride, 11:HatO
  switch (pad) {
  case 0:
    *motion_out = BEAT_MOTION_BOUNCE;
    *led_out = BEAT_LED_FLASH_WHITE;
    *color_out = 0;
    return BEAT_PART_DRUM_KICK;
  case 1:
  case 2:
  case 3:
    *motion_out = BEAT_MOTION_SWING;
    *led_out = BEAT_LED_FLASH_COLOR;
    *color_out = 1;
    return BEAT_PART_DRUM_SNARE;
  case 7:
  case 8:
  case 11:
    *motion_out = BEAT_MOTION_NOD;
    *led_out = BEAT_LED_FLASH_COLOR;
    *color_out = 2;
    return BEAT_PART_DRUM_HIHAT;
  case 9:
  case 10:
    *motion_out = BEAT_MOTION_CRASH;
    *led_out = BEAT_LED_RAINBOW;
    *color_out = 3;
    return BEAT_PART_DRUM_OTHER;
  default:
    *motion_out = BEAT_MOTION_NOD;
    *led_out = BEAT_LED_FLASH_COLOR;
    *color_out = 4;
    return BEAT_PART_DRUM_OTHER;
  }
}

static bool name_contains_ci(const char* haystack, const char* needle)
{
  if (!haystack || !needle || !needle[0]) return false;
  const size_t nlen = strlen(needle);
  for (const char* p = haystack; *p; ++p) {
    if (strncasecmp(p, needle, nlen) == 0) return true;
  }
  return false;
}

static uint8_t classify_voice_shot(const char* name)
{
  if (!name || !name[0]) return BEAT_VOICE_NONE;
  if (strcasecmp(name, "HEY") == 0 || name_contains_ci(name, "v_Hey")) return BEAT_VOICE_HEY;
  if (strcasecmp(name, "YEAH") == 0 || name_contains_ci(name, "v_Yeah")) return BEAT_VOICE_YEAH;
  if (strcasecmp(name, "GO") == 0 || name_contains_ci(name, "v_Go")) return BEAT_VOICE_GO;
  if (strcasecmp(name, "HAI") == 0 || name_contains_ci(name, "v_jp_Hai")) return BEAT_VOICE_HAI;
  if (strcasecmp(name, "VOICE 1") == 0 || name_contains_ci(name, "v_1")) return BEAT_VOICE_1;
  if (strcasecmp(name, "VOICE 2") == 0 || name_contains_ci(name, "v_2")) return BEAT_VOICE_2;
  if (strcasecmp(name, "VOICE 3") == 0 || name_contains_ci(name, "v_3")) return BEAT_VOICE_3;
  if (strcasecmp(name, "VOICE 4") == 0 || name_contains_ci(name, "v_4")) return BEAT_VOICE_4;
  if (name_contains_ci(name, "VOICE") || name_contains_ci(name, "VOCAL")) return BEAT_VOICE_GENERIC;
  return BEAT_VOICE_NONE;
}

static void enqueue_raw(const beat_dance_packet_t& pkt_in)
{
#if !defined(M5UNIFIED_PC_BUILD)
  if (!s_tx_queue || !s_ready) return;
  beat_dance_packet_t pkt = pkt_in;
  pkt.magic[0] = BEAT_DANCE_MAGIC_0;
  pkt.magic[1] = BEAT_DANCE_MAGIC_1;
  pkt.seq_num = s_seq_num++;
  // Non-blocking: never stall audio/loop/UI tasks if radio is briefly busy.
  (void)xQueueSend(s_tx_queue, &pkt, 0);
#else
  (void)pkt_in;
#endif
}

#if !defined(M5UNIFIED_PC_BUILD)
static bool start_radio_locked(void)
{
  if (s_ready) return true;
  sampler_audio_t::releaseUnusedSynthSustainCacheMemory();
  if (!kanplay_ns::task_wifi_t::acquireEspNowRadio(s_channel)) {
    return false;
  }

  esp_err_t err = esp_now_init();
  if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
    printf("[KP:ESPNOW_INIT] status=FAIL reason=esp_now_init err=%d\n", (int)err);
    kanplay_ns::task_wifi_t::releaseEspNowRadio();
    return false;
  }

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, s_broadcast_mac, ESP_NOW_ETH_ALEN);
  peer.channel = s_channel;
  peer.ifidx = WIFI_IF_STA;
  peer.encrypt = false;
  err = esp_now_add_peer(&peer);
  if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
    printf("[KP:ESPNOW_INIT] status=FAIL reason=add_peer err=%d\n", (int)err);
    esp_now_deinit();
    kanplay_ns::task_wifi_t::releaseEspNowRadio();
    return false;
  }

  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  s_ready = true;
  printf("[KP:ESPNOW_INIT] status=OK ch=%u broadcast=true mac=%02X:%02X:%02X:%02X:%02X:%02X\n",
         (unsigned)s_channel, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return true;
}

static void stop_radio_locked(void)
{
  if (!s_ready) return;
  s_ready = false;
  esp_now_deinit();
  kanplay_ns::task_wifi_t::releaseEspNowRadio();
  printf("[KP:ESPNOW] suspended for Wi-Fi\n");
}

static void tx_task_func(void*)
{
  beat_dance_packet_t pkt;
  for (;;) {
    if (xQueueReceive(s_tx_queue, &pkt, portMAX_DELAY) != pdTRUE) {
      continue;
    }
    if (!s_ready) continue;

    esp_err_t err = ESP_FAIL;
    if (xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      if (s_ready) {
        err = esp_now_send(s_broadcast_mac, reinterpret_cast<const uint8_t*>(&pkt), sizeof(pkt));
      }
      xSemaphoreGive(s_radio_mutex);
    }

    if (err == ESP_OK) {
      ++s_tx_ok_count;
      const uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
      const bool important = (pkt.event_type == BEAT_EVENT_PAD_HIT) ||
                             (pkt.event_type == BEAT_EVENT_STOP) ||
                             (pkt.event_type == BEAT_EVENT_FX) ||
                             (pkt.event_type == BEAT_EVENT_SECTION);
      if (important || (uint32_t)(now - s_last_tx_log_ms) >= 1000u) {
        s_last_tx_log_ms = now;
        printf("[KP:TX_BEAT] seq=%u type=%u part=%u note=%u vel=%u bpm=%.1f flags=0x%02X ok=%lu fail=%lu\n",
               (unsigned)pkt.seq_num, (unsigned)pkt.event_type, (unsigned)pkt.part_id,
               (unsigned)pkt.note_number, (unsigned)pkt.velocity,
               pkt.bpm_x10 / 10.0f, (unsigned)pkt.flags,
               (unsigned long)s_tx_ok_count, (unsigned long)s_tx_fail_count);
      }
    } else {
      ++s_tx_fail_count;
    }
  }
}
#endif

} // namespace

bool init(uint8_t channel)
{
  s_channel = (channel >= 1 && channel <= 13) ? channel : 1;
#if !defined(M5UNIFIED_PC_BUILD)
  if (!s_radio_mutex) {
    s_radio_mutex = xSemaphoreCreateMutex();
  }
  if (!s_tx_queue) {
    s_tx_queue = xQueueCreate(32, sizeof(beat_dance_packet_t));
  }
  if (!s_tx_task && s_tx_queue) {
    // Core 0 keeps Wi-Fi/ESP-NOW TX completely off Core 1 (audio/UI).
    xTaskCreatePinnedToCore(tx_task_func, "bd_tx", 3072, nullptr,
                            tskIDLE_PRIORITY + 1, &s_tx_task, 0);
  }
  kanplay_ns::task_wifi_t::registerEspNowSuspendCallback(&suspendForWiFi);

  bool ok = false;
  if (s_radio_mutex && xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    s_suspended_for_wifi = false;
    ok = start_radio_locked();
    xSemaphoreGive(s_radio_mutex);
  }
  return ok;
#else
  s_ready = true;
  return true;
#endif
}

void suspendForWiFi(void)
{
#if !defined(M5UNIFIED_PC_BUILD)
  s_suspended_for_wifi = true;
  s_resume_not_before_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) + 800u;
  if (s_radio_mutex && xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
    stop_radio_locked();
    xSemaphoreGive(s_radio_mutex);
  }
#endif
}

bool isReady(void)
{
  return s_ready;
}

void service(uint32_t now_ms,
             bool wifi_idle,
             bool ble_active,
             uint16_t bpm_x10,
             uint8_t key_mood,
             uint8_t step_phase,
             uint8_t flags)
{
#if !defined(M5UNIFIED_PC_BUILD)
  if (!s_radio_mutex || !s_tx_queue) return;

  // BLE MIDI and Wi-Fi/ESP-NOW share the 2.4 GHz radio and internal DRAM.
  if (ble_active || !wifi_idle) {
    if (s_ready) {
      suspendForWiFi();
    }
    s_resume_not_before_ms = now_ms + 800u;
    return;
  }

  // Auto-resume ESP-NOW once Wi-Fi UI / update check has cleanly finished.
  if (!s_ready && (int32_t)(now_ms - s_resume_not_before_ms) >= 0) {
    if (xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(20)) == pdTRUE) {
      s_suspended_for_wifi = false;
      if (!start_radio_locked()) {
        s_resume_not_before_ms = now_ms + 1500u;
      }
      xSemaphoreGive(s_radio_mutex);
    }
  }
#endif

  if (!s_ready) return;

  // ~30 Hz (every 33ms) 3-bus audio envelope snapshot from 1ms I2S mixer.
  if ((uint32_t)(now_ms - s_last_env_ms) >= 33u) {
    s_last_env_ms = now_ms;
    uint8_t beat_env = 0, parts_env = 0, music_env = 0, duck = 0;
    sampler_audio_t::consumeEnvelopeSnapshot(&beat_env, &parts_env, &music_env, &duck);

    const bool active_audio = (beat_env > 3) || (parts_env > 3) || (music_env > 3) ||
                              ((flags & BEAT_FLAG_PLAYING) != 0);
    if (active_audio) {
      beat_dance_packet_t pkt = {};
      pkt.target_id = 0;
      pkt.event_type = BEAT_EVENT_ENVELOPE;
      pkt.part_id = key_mood;
      pkt.note_number = beat_env;
      pkt.velocity = parts_env;
      pkt.motion_id = music_env;
      pkt.bpm_x10 = bpm_x10;
      pkt.led_pattern = step_phase & 0x3Fu;
      pkt.led_color_idx = duck;
      pkt.flags = flags;
      pkt.extra = 0;
      enqueue_raw(pkt);
      s_last_heartbeat_ms = now_ms;
      return;
    }
  }

  // Idle heartbeat every 1000ms so Stack-chan & logs can verify link liveness even while stopped.
  if ((uint32_t)(now_ms - s_last_heartbeat_ms) >= 1000u) {
    s_last_heartbeat_ms = now_ms;
    enqueueTick(step_phase, bpm_x10, key_mood, flags, 0);
  }
}

void enqueueDrumPadHit(uint8_t pad, uint8_t velocity, uint16_t bpm_x10,
                       uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  uint8_t motion = BEAT_MOTION_NONE;
  uint8_t led = BEAT_LED_NONE;
  uint8_t color = 0;
  const uint8_t part = classify_drum_part(pad, &motion, &led, &color);

  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_PAD_HIT;
  pkt.part_id = part;
  pkt.note_number = pad;
  pkt.velocity = velocity > 127 ? 127 : (velocity == 0 ? 1 : velocity);
  pkt.motion_id = motion;
  pkt.bpm_x10 = bpm_x10;
  pkt.led_pattern = led;
  pkt.led_color_idx = color;
  pkt.flags = flags;
  pkt.extra = pad;
  enqueue_raw(pkt);
}

void enqueueSamplerPadHit(uint8_t pad, const char* slot_name, uint8_t velocity,
                          uint16_t bpm_x10, uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  const uint8_t voice_id = classify_voice_shot(slot_name);

  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_PAD_HIT;
  if (voice_id != BEAT_VOICE_NONE) {
    pkt.part_id = BEAT_PART_VOICE_SHOT;
    pkt.note_number = voice_id;
    pkt.motion_id = BEAT_MOTION_SING;
    pkt.led_pattern = BEAT_LED_RAINBOW;
    pkt.led_color_idx = voice_id;
  } else {
    pkt.part_id = BEAT_PART_SAMPLER_PAD;
    pkt.note_number = pad;
    pkt.motion_id = BEAT_MOTION_BOUNCE;
    pkt.led_pattern = BEAT_LED_FLASH_COLOR;
    pkt.led_color_idx = pad % 6;
  }
  pkt.velocity = velocity > 127 ? 127 : (velocity == 0 ? 110 : velocity);
  pkt.bpm_x10 = bpm_x10;
  pkt.flags = flags;
  pkt.extra = pad;
  enqueue_raw(pkt);
}

void enqueueSynthPadHit(uint8_t part_id, uint8_t pad, uint8_t note, uint8_t velocity,
                        uint16_t bpm_x10, uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_PAD_HIT;
  pkt.part_id = part_id;
  pkt.note_number = note;
  pkt.velocity = velocity > 127 ? 127 : (velocity == 0 ? 100 : velocity);
  pkt.motion_id = (part_id == BEAT_PART_BASS)  ? BEAT_MOTION_BOUNCE
                : (part_id == BEAT_PART_CHORD) ? BEAT_MOTION_SWING
                                               : BEAT_MOTION_NOD;
  pkt.bpm_x10 = bpm_x10;
  pkt.led_pattern = BEAT_LED_FLASH_COLOR;
  pkt.led_color_idx = pad % 6;
  pkt.flags = flags;
  pkt.extra = pad;
  enqueue_raw(pkt);
}

void enqueueTick(uint8_t step_phase, uint16_t bpm_x10, uint8_t key_mood,
                 uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_TICK;
  pkt.part_id = BEAT_PART_MASTER;
  pkt.note_number = step_phase & 0x3Fu;
  pkt.velocity = key_mood;
  pkt.motion_id = BEAT_MOTION_NONE;
  pkt.bpm_x10 = bpm_x10;
  pkt.flags = flags;
  enqueue_raw(pkt);
}

void enqueueStop(uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_STOP;
  pkt.part_id = BEAT_PART_MASTER;
  pkt.flags = flags & (uint8_t)~BEAT_FLAG_PLAYING;
  enqueue_raw(pkt);
}

void enqueueFx(uint8_t fx_kind, bool active, uint8_t value,
               uint16_t bpm_x10, uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
#if !defined(M5UNIFIED_PC_BUILD)
  const uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
  if (fx_kind == BEAT_FX_SCRATCH) {
    const bool state_edge = (active != s_last_scratch_active);
    const bool dir_flip = active && s_last_scratch_active &&
                          ((value >= 128) != (s_last_scratch_val >= 128));
    // Rate-limit continuous scratch motion to ~28 Hz (35ms), always passing state edges & flips
    if (!state_edge && !dir_flip && (uint32_t)(now - s_last_scratch_tx_ms) < 35u) {
      return;
    }
    s_last_scratch_tx_ms = now;
    s_last_scratch_active = active;
    s_last_scratch_val = value;
  } else if (fx_kind == BEAT_FX_GATER) {
    const bool state_edge = (active != s_last_gater_active);
    if (!state_edge && (uint32_t)(now - s_last_gater_param_tx_ms) < 60u) {
      return;
    }
    s_last_gater_param_tx_ms = now;
    s_last_gater_active = active;
  } else if (fx_kind == BEAT_FX_SPEED) {
    const bool state_edge = (active != s_last_speed_active);
    const bool dir_flip = active && s_last_speed_active &&
                          ((value >= 128) != (s_last_speed_val >= 128));
    // Rate-limit smooth speed ramps to ~22 Hz (45ms), always passing edges & 1.00x return
    if (!state_edge && !dir_flip && (uint32_t)(now - s_last_speed_tx_ms) < 45u) {
      return;
    }
    s_last_speed_tx_ms = now;
    s_last_speed_active = active;
    s_last_speed_val = value;
  }
#endif
  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_FX;
  pkt.part_id = fx_kind;
  pkt.note_number = active ? 1 : 0;
  pkt.velocity = value;
  pkt.bpm_x10 = bpm_x10;
  pkt.flags = flags;
  enqueue_raw(pkt);
}

void enqueueSection(uint8_t section_idx, bool pending, uint8_t key_mood,
                    uint16_t bpm_x10, uint8_t flags, uint8_t target_id)
{
  if (!s_ready) return;
  beat_dance_packet_t pkt = {};
  pkt.target_id = target_id;
  pkt.event_type = BEAT_EVENT_SECTION;
  pkt.part_id = section_idx & 0x03u;
  pkt.note_number = key_mood;
  pkt.bpm_x10 = bpm_x10;
  pkt.flags = flags;
  pkt.extra = pending ? 1 : 0;
  enqueue_raw(pkt);
}

} // namespace espnow
} // namespace sampler_ns

#endif // defined(KANPLAY_SAMPLER)
