// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

#ifndef KANPLAY_TASK_WIFI_HPP
#define KANPLAY_TASK_WIFI_HPP

#include <stddef.h>

/*
task_wifi は WiFi通信を利用するタスクです。
*/

namespace kanplay_ns {
//-------------------------------------------------------------------------
class task_wifi_t {
public:
    bool start(void);
    bool stop(void);
    // NVSに保存済みのSTA設定があるか。Wi-Fiドライバを起動せず確認できる。
    static bool hasSavedSTAConfig(void);
    // 保存済み接続先SSIDを読む。パスワードは返さず、Wi-Fiも起動しない。
    static bool getSavedSTASSID(char* out, size_t out_size);
#if defined(KANPLAY_SAMPLER)
    // Shared Wi-Fi driver handoff for low-latency Beat Dance ESP-NOW TX.
    static void registerEspNowSuspendCallback(void (*cb)(void));
    static bool acquireEspNowRadio(uint8_t channel);
    static void releaseEspNowRadio(void);
#endif
private:
    static void task_func(task_wifi_t* me);
};

//-------------------------------------------------------------------------
}; // namespace kanplay_ns

#endif
