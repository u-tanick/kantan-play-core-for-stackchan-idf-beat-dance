// SPDX-License-Identifier: MIT
// Lightweight ESP-NOW Beat Dance sender for KANTAN Sampler (CoreS3).
// Decouples all radio sends from the 1ms I2S audio task via a FreeRTOS queue
// and cooperates cleanly with task_wifi (File Editor / Setup AP / OTA).

#ifndef KANTAN_SAMPLER_ESPNOW_HPP
#define KANTAN_SAMPLER_ESPNOW_HPP

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "beat_dance_packet.h"

namespace sampler_ns {
namespace espnow {

// Step 6: Multi-Stack-chan peer discovery & unicast selection (max 8 peers, zero DRAM bloat)
static constexpr uint8_t kMaxPeers = 8;

struct peer_info_t {
  uint8_t mac[6];
  char    label[8];     // e.g. "SC-C9A8"
  int8_t  rssi;         // dBm (-127 if loaded from SD and not yet seen in current scan)
  bool    selected;     // checked in Selected Peers unicast mode
  bool    seen_in_scan; // true if responded in last/current scan
  uint8_t face_style;
  uint8_t face_color;
};

// Initialize sender queue, Core 0 TX task, and register task_wifi suspend hook.
// Safe to call once during sampler_ns::init().
bool init(uint8_t channel = 1);

// Suspend ESP-NOW immediately so task_wifi (File Editor / Setup AP / OTA) can
// take exclusive ownership of the Wi-Fi radio.
void suspendForWiFi(void);

// Periodic service called from sampler_ns::update() (UI/main loop).
// Handles automatic ESP-NOW resume after Wi-Fi closes, drains discovery replies,
// emits scan bursts during active scan, and streams 30 Hz audio envelopes.
void service(uint32_t now_ms,
             bool wifi_idle,
             bool ble_active,
             uint16_t bpm_x10,
             uint8_t key_mood,
             uint8_t step_phase,
             uint8_t flags);

// Step 6: Peer routing & wireless scan control (thread-safe, non-blocking)
bool isBroadcastAll(void);
void setBroadcastAll(bool broadcast);
uint8_t peerCount(void);
uint8_t selectedPeerCount(void);
bool getPeer(uint8_t index, peer_info_t* out);
bool togglePeerSelected(uint8_t index);
void startScan(uint32_t now_ms);
void cancelScan(void);
bool isScanning(void);
bool consumeUiDirty(bool* scan_finished_out = nullptr);

// Step 6: Compact JSON persistence helpers for /sampler/stackchan_peers.json
bool loadPeersFromJson(const char* json, size_t len);
size_t formatPeersToJson(char* out, size_t out_cap);

// Non-blocking enqueue helpers (safe from loop_clock_task and UI loop).
void enqueueDrumPadHit(uint8_t pad, uint8_t velocity, uint16_t bpm_x10,
                       uint8_t flags, uint8_t target_id = 0);

void enqueueSamplerPadHit(uint8_t pad, const char* slot_name, uint8_t velocity,
                          uint16_t bpm_x10, uint8_t flags, uint8_t target_id = 0);

// Step 0: Chord / Bass / Melody pad hit hook (GM and PCM/.ktsynth paths)
void enqueueSynthPadHit(uint8_t part_id, uint8_t pad, uint8_t note, uint8_t velocity,
                        uint16_t bpm_x10, uint8_t flags, uint8_t target_id = 0);

void enqueueTick(uint8_t step_phase, uint16_t bpm_x10, uint8_t key_mood,
                 uint8_t flags, uint8_t target_id = 0);

void enqueueStop(uint8_t flags, uint8_t target_id = 0);

// Phase 2 enqueue hooks (FX: Scratch / Gater, Loop Section: S1-S4)
void enqueueFx(uint8_t fx_kind, bool active, uint8_t value,
               uint16_t bpm_x10, uint8_t flags, uint8_t target_id = 0);

void enqueueSection(uint8_t section_idx, bool pending, uint8_t key_mood,
                    uint16_t bpm_x10, uint8_t flags, uint8_t target_id = 0);

bool isReady(void);

} // namespace espnow
} // namespace sampler_ns

#endif // KANTAN_SAMPLER_ESPNOW_HPP
