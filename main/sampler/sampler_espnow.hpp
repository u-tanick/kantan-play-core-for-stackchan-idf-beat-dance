// SPDX-License-Identifier: MIT
// Lightweight ESP-NOW Beat Dance sender for KANTAN Sampler (CoreS3).
// Decouples all radio sends from the 1ms I2S audio task via a FreeRTOS queue
// and cooperates cleanly with task_wifi (File Editor / Setup AP / OTA).

#ifndef KANTAN_SAMPLER_ESPNOW_HPP
#define KANTAN_SAMPLER_ESPNOW_HPP

#include <stdint.h>
#include <stdbool.h>
#include "beat_dance_packet.h"

namespace sampler_ns {
namespace espnow {

// Initialize sender queue, Core 0 TX task, and register task_wifi suspend hook.
// Safe to call once during sampler_ns::init().
bool init(uint8_t channel = 1);

// Suspend ESP-NOW immediately so task_wifi (File Editor / Setup AP / OTA) can
// take exclusive ownership of the Wi-Fi radio.
void suspendForWiFi(void);

// Periodic service called from sampler_ns::update() (UI/main loop).
// Handles automatic ESP-NOW resume after Wi-Fi closes and streams 30 Hz
// 3-bus audio envelopes (or 1 Hz idle heartbeat ticks).
void service(uint32_t now_ms,
             bool wifi_idle,
             bool ble_active,
             uint16_t bpm_x10,
             uint8_t key_mood,
             uint8_t step_phase,
             uint8_t flags);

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
