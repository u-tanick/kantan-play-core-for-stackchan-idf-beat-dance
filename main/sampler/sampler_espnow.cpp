// SPDX-License-Identifier: MIT
#if defined(KANPLAY_SAMPLER)

#include "sampler_espnow.hpp"
#include "sampler_audio.hpp"
#include "../task_wifi.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#if !defined(M5UNIFIED_PC_BUILD)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <esp_idf_version.h>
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

// Step 6: Multi-Stack-chan peer table, broadcast/unicast routing, & discovery state
static bool s_broadcast_all = true; // DEFAULT: ALL (Broadcast)
static peer_info_t s_peers[kMaxPeers] = {};
static uint8_t s_peer_count = 0;
static uint8_t s_self_mac[6] = {};
static bool s_scan_active = false;
static uint32_t s_scan_end_ms = 0;
static uint32_t s_scan_next_burst_ms = 0;
static uint32_t s_scan_nonce = 1;
static bool s_ui_dirty = false;
static bool s_scan_just_finished = false;
static volatile bool s_peers_sync_pending = false;

// Lock-free SPSC ring buffer for ultra-lightweight Wi-Fi RX callback -> UI loop drain
struct disco_rx_item_t {
  uint8_t mac[6];
  char    label[4];
  int8_t  rssi;
  uint8_t face_style;
  uint8_t face_color;
};
static constexpr uint8_t kDiscoRingMask = 15u;
static disco_rx_item_t s_disco_ring[16] = {};
static volatile uint8_t s_disco_head = 0;
static volatile uint8_t s_disco_tail = 0;

// Discriminated TX queue item so both 16B BeatDance and 20B Discovery share Core 0 bd_tx task
struct tx_item_t {
  bool is_disco;
  union {
    beat_dance_packet_t beat;
    beat_disco_packet_t disco;
  };
};

// Track registered unicast ESP-NOW peers on Core 0 (only touched under s_radio_mutex)
static uint8_t s_reg_unicast_macs[kMaxPeers][6] = {};
static uint8_t s_reg_unicast_count = 0;

#if !defined(M5UNIFIED_PC_BUILD)
static QueueHandle_t s_tx_queue = nullptr;
static SemaphoreHandle_t s_radio_mutex = nullptr;
static TaskHandle_t s_tx_task = nullptr;
static portMUX_TYPE s_peer_spinlock = portMUX_INITIALIZER_UNLOCKED;
static const uint8_t s_broadcast_mac[ESP_NOW_ETH_ALEN] = {
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
};
#endif

static void format_short_label(const uint8_t mac[6], const char raw_label[4], char out[8])
{
  bool valid_raw = (raw_label != nullptr);
  if (valid_raw) {
    for (int i = 0; i < 4; ++i) {
      const char c = raw_label[i];
      const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
      if (!ok) { valid_raw = false; break; }
    }
  }
  if (valid_raw) {
    out[0] = 'S'; out[1] = 'C'; out[2] = '-';
    for (int i = 0; i < 4; ++i) {
      char c = raw_label[i];
      if (c >= 'a' && c <= 'f') c = (char)(c - 'a' + 'A');
      out[3 + i] = c;
    }
    out[7] = '\0';
  } else {
    snprintf(out, 8, "SC-%02X%02X", (unsigned)mac[4], (unsigned)mac[5]);
  }
}

static bool mac_equal(const uint8_t a[6], const uint8_t b[6])
{
  return memcmp(a, b, 6) == 0;
}

static void sort_peers_locked(void)
{
  // Insertion sort: seen_in_scan first, then strongest RSSI descending, then label ascending
  for (uint8_t i = 1; i < s_peer_count; ++i) {
    const peer_info_t key = s_peers[i];
    int j = (int)i - 1;
    while (j >= 0) {
      const peer_info_t& cur = s_peers[j];
      bool key_better = false;
      if (key.seen_in_scan != cur.seen_in_scan) {
        key_better = key.seen_in_scan;
      } else if (key.rssi != cur.rssi) {
        key_better = (key.rssi > cur.rssi);
      } else {
        key_better = (strcmp(key.label, cur.label) < 0);
      }
      if (!key_better) break;
      s_peers[j + 1] = s_peers[j];
      --j;
    }
    s_peers[j + 1] = key;
  }
}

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
  tx_item_t item = {};
  item.is_disco = false;
  item.beat = pkt_in;
  item.beat.magic[0] = BEAT_DANCE_MAGIC_0;
  item.beat.magic[1] = BEAT_DANCE_MAGIC_1;
  item.beat.seq_num = s_seq_num++;
  // Non-blocking: never stall audio/loop/UI tasks if radio is briefly busy.
  (void)xQueueSend(s_tx_queue, &item, 0);
#else
  (void)pkt_in;
#endif
}

static void enqueue_scan_req(uint32_t nonce)
{
#if !defined(M5UNIFIED_PC_BUILD)
  if (!s_tx_queue || !s_ready) return;
  tx_item_t item = {};
  item.is_disco = true;
  item.disco.magic[0] = BEAT_DISCO_MAGIC_0;
  item.disco.magic[1] = BEAT_DISCO_MAGIC_1;
  item.disco.type = BEAT_DISCO_SCAN_REQ;
  item.disco.version = BEAT_DISCO_VERSION;
  item.disco.scan_nonce = nonce;
  memcpy(item.disco.mac, s_self_mac, 6);
  (void)xQueueSend(s_tx_queue, &item, 0);
#else
  (void)nonce;
#endif
}

#if !defined(M5UNIFIED_PC_BUILD)
// Ultra-lightweight Wi-Fi RX callback: zero mutexes, zero printf, zero heap alloc!
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 1)
static void on_espnow_recv(const esp_now_recv_info_t* recv_info, const uint8_t* data, int len)
#else
static void on_espnow_recv(const uint8_t* mac_addr, const uint8_t* data, int len)
#endif
{
  if (!data || len != (int)sizeof(beat_disco_packet_t)) return;
  if (data[0] != BEAT_DISCO_MAGIC_0 || data[1] != BEAT_DISCO_MAGIC_1) return;
  beat_disco_packet_t pkt;
  memcpy(&pkt, data, sizeof(pkt));
  if (pkt.type != BEAT_DISCO_SCAN_ANNOUNCE) return;

  const uint8_t next = (uint8_t)((s_disco_head + 1u) & kDiscoRingMask);
  if (next == s_disco_tail) return; // ring full, drop safely

  disco_rx_item_t& slot = s_disco_ring[s_disco_head];
  memcpy(slot.mac, pkt.mac, 6);
  memcpy(slot.label, pkt.label, 4);
  slot.face_style = pkt.face_style;
  slot.face_color = pkt.face_color;
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 1)
  slot.rssi = (recv_info && recv_info->rx_ctrl) ? (int8_t)recv_info->rx_ctrl->rssi : (int8_t)-70;
  if (recv_info && recv_info->src_addr) {
    // Prefer actual Wi-Fi STA source MAC if payload MAC was all-zero
    bool all_zero = true;
    for (int i = 0; i < 6; ++i) { if (slot.mac[i] != 0) { all_zero = false; break; } }
    if (all_zero) memcpy(slot.mac, recv_info->src_addr, 6);
  }
#else
  slot.rssi = -60;
  if (mac_addr) {
    bool all_zero = true;
    for (int i = 0; i < 6; ++i) { if (slot.mac[i] != 0) { all_zero = false; break; } }
    if (all_zero) memcpy(slot.mac, mac_addr, 6);
  }
#endif
  s_disco_head = next;
}

static void sync_unicast_peers_locked(void)
{
  // Snapshot desired selected MACs
  uint8_t want_macs[kMaxPeers][6] = {};
  uint8_t want_count = 0;
  portENTER_CRITICAL(&s_peer_spinlock);
  for (uint8_t i = 0; i < s_peer_count && want_count < kMaxPeers; ++i) {
    if (s_peers[i].selected) {
      memcpy(want_macs[want_count++], s_peers[i].mac, 6);
    }
  }
  portEXIT_CRITICAL(&s_peer_spinlock);

  // Remove stale unicast peers no longer selected
  for (uint8_t i = 0; i < s_reg_unicast_count; ) {
    bool still_wanted = false;
    for (uint8_t j = 0; j < want_count; ++j) {
      if (mac_equal(s_reg_unicast_macs[i], want_macs[j])) { still_wanted = true; break; }
    }
    if (!still_wanted) {
      if (esp_now_is_peer_exist(s_reg_unicast_macs[i])) {
        (void)esp_now_del_peer(s_reg_unicast_macs[i]);
      }
      if (i + 1u < s_reg_unicast_count) {
        memcpy(s_reg_unicast_macs[i], s_reg_unicast_macs[s_reg_unicast_count - 1u], 6);
      }
      --s_reg_unicast_count;
    } else {
      ++i;
    }
  }

  // Register newly selected unicast peers on Ch s_channel (encrypt=false)
  for (uint8_t j = 0; j < want_count; ++j) {
    if (!esp_now_is_peer_exist(want_macs[j])) {
      esp_now_peer_info_t peer = {};
      memcpy(peer.peer_addr, want_macs[j], ESP_NOW_ETH_ALEN);
      peer.channel = s_channel;
      peer.ifidx = WIFI_IF_STA;
      peer.encrypt = false;
      (void)esp_now_add_peer(&peer);
    }
    bool tracked = false;
    for (uint8_t i = 0; i < s_reg_unicast_count; ++i) {
      if (mac_equal(s_reg_unicast_macs[i], want_macs[j])) { tracked = true; break; }
    }
    if (!tracked && s_reg_unicast_count < kMaxPeers) {
      memcpy(s_reg_unicast_macs[s_reg_unicast_count++], want_macs[j], 6);
    }
  }
  s_peers_sync_pending = false;
}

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

  (void)esp_now_register_recv_cb(on_espnow_recv);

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

  s_reg_unicast_count = 0;
  sync_unicast_peers_locked();

  esp_read_mac(s_self_mac, ESP_MAC_WIFI_STA);
  s_ready = true;
  printf("[KP:ESPNOW_INIT] status=OK ch=%u broadcast=%s peers=%u sel=%u mac=%02X:%02X:%02X:%02X:%02X:%02X\n",
         (unsigned)s_channel, s_broadcast_all ? "true" : "false",
         (unsigned)s_peer_count, (unsigned)selectedPeerCount(),
         s_self_mac[0], s_self_mac[1], s_self_mac[2], s_self_mac[3], s_self_mac[4], s_self_mac[5]);
  return true;
}

static void stop_radio_locked(void)
{
  if (!s_ready) return;
  s_ready = false;
  s_reg_unicast_count = 0;
  esp_now_deinit();
  kanplay_ns::task_wifi_t::releaseEspNowRadio();
  printf("[KP:ESPNOW] suspended for Wi-Fi\n");
}

static void tx_task_func(void*)
{
  tx_item_t item;
  for (;;) {
    if (xQueueReceive(s_tx_queue, &item, portMAX_DELAY) != pdTRUE) {
      continue;
    }
    if (!s_ready) continue;

    if (item.is_disco) {
      if (xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(15)) == pdTRUE) {
        if (s_ready) {
          const esp_err_t de = esp_now_send(s_broadcast_mac,
                                            reinterpret_cast<const uint8_t*>(&item.disco),
                                            sizeof(item.disco));
          printf("[KP:DISCO] SCAN_REQ tx nonce=0x%08lx err=%d\n",
                 (unsigned long)item.disco.scan_nonce, (int)de);
        }
        xSemaphoreGive(s_radio_mutex);
      }
      continue;
    }

    // Snapshot routing decision under ~100ns spinlock
    bool bcast = true;
    uint8_t dest_macs[kMaxPeers][6] = {};
    uint8_t dest_count = 0;
    portENTER_CRITICAL(&s_peer_spinlock);
    bcast = s_broadcast_all;
    if (!bcast) {
      for (uint8_t i = 0; i < s_peer_count && dest_count < kMaxPeers; ++i) {
        if (s_peers[i].selected) {
          memcpy(dest_macs[dest_count++], s_peers[i].mac, 6);
        }
      }
    }
    portEXIT_CRITICAL(&s_peer_spinlock);

    if (!bcast && dest_count == 0) {
      continue; // Selected mode with 0 peers checked -> cleanly muted
    }

    esp_err_t err = ESP_FAIL;
    if (xSemaphoreTake(s_radio_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      if (s_ready) {
        if (s_peers_sync_pending) {
          sync_unicast_peers_locked();
        }
        if (bcast) {
          err = esp_now_send(s_broadcast_mac,
                             reinterpret_cast<const uint8_t*>(&item.beat),
                             sizeof(item.beat));
        } else {
          esp_err_t any_ok = ESP_FAIL;
          for (uint8_t i = 0; i < dest_count; ++i) {
            const esp_err_t uerr = esp_now_send(dest_macs[i],
                                                reinterpret_cast<const uint8_t*>(&item.beat),
                                                sizeof(item.beat));
            if (uerr == ESP_OK) { any_ok = ESP_OK; }
          }
          err = any_ok;
        }
      }
      xSemaphoreGive(s_radio_mutex);
    }

    if (err == ESP_OK) {
      ++s_tx_ok_count;
      const uint32_t now = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
      const bool important = (item.beat.event_type == BEAT_EVENT_PAD_HIT) ||
                             (item.beat.event_type == BEAT_EVENT_STOP) ||
                             (item.beat.event_type == BEAT_EVENT_FX) ||
                             (item.beat.event_type == BEAT_EVENT_SECTION);
      if (important || (uint32_t)(now - s_last_tx_log_ms) >= 1000u) {
        s_last_tx_log_ms = now;
        printf("[KP:TX_BEAT] seq=%u type=%u part=%u note=%u vel=%u bpm=%.1f dm=%u flags=0x%02X dst=%s ok=%lu fail=%lu\n",
               (unsigned)item.beat.seq_num, (unsigned)item.beat.event_type, (unsigned)item.beat.part_id,
               (unsigned)item.beat.note_number, (unsigned)item.beat.velocity,
               item.beat.bpm_x10 / 10.0f, (unsigned)BEAT_FLAG_GET_DANCE(item.beat.flags),
               (unsigned)item.beat.flags,
               bcast ? "BCAST" : "UCAST",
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
    s_tx_queue = xQueueCreate(32, sizeof(tx_item_t));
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

  // Step 6: Drain incoming SCAN_ANNOUNCE packets from lock-free RX ring buffer
  while (s_disco_tail != s_disco_head) {
    const disco_rx_item_t rx = s_disco_ring[s_disco_tail];
    s_disco_tail = (uint8_t)((s_disco_tail + 1u) & kDiscoRingMask);

    char lbl[8];
    format_short_label(rx.mac, rx.label, lbl);
    bool updated = false;
#if !defined(M5UNIFIED_PC_BUILD)
    portENTER_CRITICAL(&s_peer_spinlock);
#endif
    int found = -1;
    for (uint8_t i = 0; i < s_peer_count; ++i) {
      if (mac_equal(s_peers[i].mac, rx.mac)) { found = (int)i; break; }
    }
    if (found >= 0) {
      peer_info_t& p = s_peers[found];
      memcpy(p.label, lbl, sizeof(p.label));
      p.rssi = rx.rssi;
      p.seen_in_scan = true;
      p.face_style = rx.face_style;
      p.face_color = rx.face_color;
      updated = true;
    } else if (s_peer_count < kMaxPeers) {
      peer_info_t& p = s_peers[s_peer_count++];
      memset(&p, 0, sizeof(p));
      memcpy(p.mac, rx.mac, 6);
      memcpy(p.label, lbl, sizeof(p.label));
      p.rssi = rx.rssi;
      p.selected = false;
      p.seen_in_scan = true;
      p.face_style = rx.face_style;
      p.face_color = rx.face_color;
      updated = true;
    } else {
      // Table full: replace weakest unselected peer if newcomer is stronger
      int victim = -1;
      for (uint8_t i = 0; i < s_peer_count; ++i) {
        if (!s_peers[i].selected) {
          if (victim < 0 || s_peers[i].rssi < s_peers[victim].rssi) { victim = (int)i; }
        }
      }
      if (victim >= 0 && rx.rssi > s_peers[victim].rssi) {
        peer_info_t& p = s_peers[victim];
        memset(&p, 0, sizeof(p));
        memcpy(p.mac, rx.mac, 6);
        memcpy(p.label, lbl, sizeof(p.label));
        p.rssi = rx.rssi;
        p.selected = false;
        p.seen_in_scan = true;
        p.face_style = rx.face_style;
        p.face_color = rx.face_color;
        updated = true;
      }
    }
    if (updated) {
      sort_peers_locked();
    }
#if !defined(M5UNIFIED_PC_BUILD)
    portEXIT_CRITICAL(&s_peer_spinlock);
#endif
    if (updated) {
      s_ui_dirty = true;
      printf("[KP:DISCO_RX] %s mac=%02X:%02X:%02X:%02X:%02X:%02X rssi=%ddB\n",
             lbl, rx.mac[0], rx.mac[1], rx.mac[2], rx.mac[3], rx.mac[4], rx.mac[5], (int)rx.rssi);
    }
  }

  // Step 6: Emit non-blocking SCAN_REQ bursts over ~1.5s window when scan is active
  if (s_scan_active) {
    if ((int32_t)(now_ms - s_scan_end_ms) >= 0) {
      s_scan_active = false;
      s_scan_just_finished = true;
      s_ui_dirty = true;
      uint8_t seen = 0;
      for (uint8_t i = 0; i < s_peer_count; ++i) { if (s_peers[i].seen_in_scan) ++seen; }
      printf("[KP:DISCO] scan complete found=%u total=%u\n", (unsigned)seen, (unsigned)s_peer_count);
    } else if ((int32_t)(now_ms - s_scan_next_burst_ms) >= 0) {
      s_scan_next_burst_ms = now_ms + 350u;
      enqueue_scan_req(s_scan_nonce);
    }
  }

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

//-------------------------------------------------------------------------
// Step 6: Multi-Stack-chan peer routing, wireless scan, and JSON persistence

bool isBroadcastAll(void)
{
  return s_broadcast_all;
}

void setBroadcastAll(bool broadcast)
{
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  s_broadcast_all = broadcast;
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  s_peers_sync_pending = true;
  s_ui_dirty = true;
  printf("[KP:PEERS] mode=%s selected=%u\n",
         broadcast ? "ALL(BCAST)" : "SELECTED(UCAST)", (unsigned)selectedPeerCount());
}

uint8_t peerCount(void)
{
  return s_peer_count;
}

uint8_t selectedPeerCount(void)
{
  uint8_t n = 0;
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  for (uint8_t i = 0; i < s_peer_count; ++i) {
    if (s_peers[i].selected) ++n;
  }
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  return n;
}

bool getPeer(uint8_t index, peer_info_t* out)
{
  if (!out) return false;
  bool ok = false;
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  if (index < s_peer_count) {
    *out = s_peers[index];
    ok = true;
  }
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  return ok;
}

bool togglePeerSelected(uint8_t index)
{
  bool new_state = false;
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  if (index < s_peer_count) {
    if (s_broadcast_all) {
      // Transitioning from ALL (where all peer checkboxes display unchecked):
      // select ONLY the clicked peer so visual state matches reality 100%.
      for (uint8_t i = 0; i < s_peer_count; ++i) { s_peers[i].selected = false; }
      s_peers[index].selected = true;
      s_broadcast_all = false;
      new_state = true;
    } else {
      s_peers[index].selected = !s_peers[index].selected;
      new_state = s_peers[index].selected;
    }
  }
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  s_peers_sync_pending = true;
  s_ui_dirty = true;
  printf("[KP:PEERS] toggle idx=%u sel=%u mode=SELECTED total_sel=%u\n",
         (unsigned)index, new_state ? 1u : 0u, (unsigned)selectedPeerCount());
  return new_state;
}

void startScan(uint32_t now_ms)
{
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  // Keep previously selected saved peers; drop stale unselected entries before fresh scan
  uint8_t kept = 0;
  for (uint8_t i = 0; i < s_peer_count; ++i) {
    if (s_peers[i].selected) {
      s_peers[i].seen_in_scan = false;
      s_peers[i].rssi = -127;
      if (kept != i) s_peers[kept] = s_peers[i];
      ++kept;
    }
  }
  s_peer_count = kept;
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  ++s_scan_nonce;
  if (s_scan_nonce == 0) s_scan_nonce = 1;
  s_scan_active = true;
  s_scan_just_finished = false;
  s_scan_end_ms = now_ms + 1500u;
  s_scan_next_burst_ms = now_ms;
  s_ui_dirty = true;
  printf("[KP:DISCO] scan start nonce=0x%08lx\n", (unsigned long)s_scan_nonce);
}

void cancelScan(void)
{
  if (s_scan_active) {
    s_scan_active = false;
    s_scan_just_finished = false;
    s_ui_dirty = true;
  }
}

bool isScanning(void)
{
  return s_scan_active;
}

bool consumeUiDirty(bool* scan_finished_out)
{
  const bool dirty = s_ui_dirty;
  const bool fin = s_scan_just_finished;
  s_ui_dirty = false;
  s_scan_just_finished = false;
  if (scan_finished_out) *scan_finished_out = fin;
  return dirty || fin;
}

static bool parse_mac_str(const char* s, uint8_t out[6])
{
  unsigned int b[6] = {};
  if (sscanf(s, "%2x:%2x:%2x:%2x:%2x:%2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
    return false;
  }
  for (int i = 0; i < 6; ++i) { out[i] = (uint8_t)(b[i] & 0xFFu); }
  return true;
}

bool loadPeersFromJson(const char* json, size_t len)
{
  if (!json || len == 0) return false;
  // Lightweight zero-heap parser for {"broadcast":true,"peers":[{"mac":"XX:..","label":"SC-XXXX","selected":true}]}
  bool bcast = true;
  const char* bpos = strstr(json, "\"broadcast\"");
  if (bpos) {
    const char* colon = strchr(bpos, ':');
    if (colon) {
      ++colon;
      while (*colon == ' ' || *colon == '\t') ++colon;
      if (strncmp(colon, "false", 5) == 0) { bcast = false; }
      else if (strncmp(colon, "true", 4) == 0) { bcast = true; }
    }
  }

  peer_info_t loaded[kMaxPeers] = {};
  uint8_t loaded_count = 0;
  const char* p = strstr(json, "\"peers\"");
  if (p) {
    while (loaded_count < kMaxPeers) {
      const char* mpos = strstr(p, "\"mac\"");
      if (!mpos) break;
      const char* q1 = strchr(mpos + 5, '\"');
      if (!q1) break;
      ++q1;
      uint8_t mac[6] = {};
      if (!parse_mac_str(q1, mac)) { p = q1; continue; }

      bool sel = true;
      const char* obj_end = strchr(q1, '}');
      const char* spos = strstr(q1, "\"selected\"");
      if (spos && (!obj_end || spos < obj_end)) {
        const char* sc = strchr(spos, ':');
        if (sc) {
          ++sc;
          while (*sc == ' ' || *sc == '\t') ++sc;
          if (strncmp(sc, "false", 5) == 0) sel = false;
        }
      }

      // Skip duplicates
      bool dup = false;
      for (uint8_t i = 0; i < loaded_count; ++i) {
        if (mac_equal(loaded[i].mac, mac)) { dup = true; break; }
      }
      if (!dup) {
        peer_info_t& dst = loaded[loaded_count++];
        memset(&dst, 0, sizeof(dst));
        memcpy(dst.mac, mac, 6);
        format_short_label(mac, nullptr, dst.label);
        dst.rssi = -127;
        dst.selected = sel;
        dst.seen_in_scan = false;
      }
      p = obj_end ? (obj_end + 1) : (q1 + 17);
    }
  }

#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  s_broadcast_all = bcast;
  s_peer_count = loaded_count;
  for (uint8_t i = 0; i < loaded_count; ++i) { s_peers[i] = loaded[i]; }
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif
  s_peers_sync_pending = true;
  printf("[KP:PEERS] loaded SD json broadcast=%s peers=%u sel=%u\n",
         bcast ? "true" : "false", (unsigned)loaded_count, (unsigned)selectedPeerCount());
  return true;
}

size_t formatPeersToJson(char* out, size_t out_cap)
{
  if (!out || out_cap < 32) return 0;
  bool bcast = true;
  peer_info_t snap[kMaxPeers] = {};
  uint8_t cnt = 0;
#if !defined(M5UNIFIED_PC_BUILD)
  portENTER_CRITICAL(&s_peer_spinlock);
#endif
  bcast = s_broadcast_all;
  cnt = s_peer_count;
  for (uint8_t i = 0; i < cnt; ++i) { snap[i] = s_peers[i]; }
#if !defined(M5UNIFIED_PC_BUILD)
  portEXIT_CRITICAL(&s_peer_spinlock);
#endif

  size_t pos = 0;
  int n = snprintf(out + pos, out_cap - pos, "{\"broadcast\":%s,\"peers\":[",
                   bcast ? "true" : "false");
  if (n < 0 || (size_t)n >= out_cap - pos) return 0;
  pos += (size_t)n;

  bool first = true;
  for (uint8_t i = 0; i < cnt; ++i) {
    // Save selected peers (and up to all scanned peers so they stay visible across reboot)
    if (!snap[i].selected && !snap[i].seen_in_scan) continue;
    n = snprintf(out + pos, out_cap - pos,
                 "%s{\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"label\":\"%s\",\"selected\":%s}",
                 first ? "" : ",",
                 snap[i].mac[0], snap[i].mac[1], snap[i].mac[2],
                 snap[i].mac[3], snap[i].mac[4], snap[i].mac[5],
                 snap[i].label,
                 snap[i].selected ? "true" : "false");
    if (n < 0 || (size_t)n >= out_cap - pos) break;
    pos += (size_t)n;
    first = false;
  }

  n = snprintf(out + pos, out_cap - pos, "]}\n");
  if (n < 0 || (size_t)n >= out_cap - pos) return 0;
  pos += (size_t)n;
  return pos;
}

} // namespace espnow
} // namespace sampler_ns

#endif // defined(KANPLAY_SAMPLER)
