// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

#include "midi_transport_usb.hpp"

#include "../common_define.hpp"
#include "../system_registry.hpp"

#include <string.h>
#include <mutex>

#if __has_include(<usb/usb_host.h>)

namespace midi_driver {

  static MIDI_Transport_USB* _instance = nullptr;
  static std::vector<uint8_t> _rx_data;
  static std::mutex mutex_rx;
  static uint16_t _hid_keyboard_events[32] = {};
  static uint8_t _hid_keyboard_event_head = 0;
  static uint8_t _hid_keyboard_event_tail = 0;
  static std::mutex mutex_hid_keyboard;
  static uint16_t _hid_gamepad_events[64] = {};
  static uint8_t _hid_gamepad_event_head = 0;
  static uint8_t _hid_gamepad_event_tail = 0;
  static std::mutex mutex_hid_gamepad;
  static bool isMIDIReady = false;


  class midi_udb_interface {
  public:
    virtual ~midi_udb_interface() {};
    virtual bool begin(void) = 0;
    virtual bool send(const std::vector<uint8_t>& data) = 0;
    virtual size_t getSendBufSize(void) = 0;
  };

  static midi_udb_interface* _midi_usb_instance = nullptr;
};


#if __has_include(<esp32-hal-tinyusb.h>)
#include <USB.h>
#include <USBMIDI.h>

// #include <esp32-hal-tinyusb.h>
#include <esp_log.h>
#include <esp_mac.h>

namespace midi_driver {

  static USBMIDI usb_midi;
/*
  struct midiEventPacket_t {
    uint8_t header;
    uint8_t byte1;
    uint8_t byte2;
    uint8_t byte3;
  };

  extern "C" uint16_t kanplay_midi_descriptor(uint8_t *dst, uint8_t *itf) {
    uint8_t str_index = tinyusb_add_string_descriptor("KANTAN Play");
    uint8_t ep_in = tinyusb_get_free_in_endpoint();
    TU_VERIFY(ep_in != 0);
    uint8_t ep_out = tinyusb_get_free_out_endpoint();
    TU_VERIFY(ep_out != 0);
    uint8_t descriptor[TUD_MIDI_DESC_LEN] = {
      TUD_MIDI_DESCRIPTOR(*itf, str_index, ep_out, (uint8_t)(0x80 | ep_in), CFG_TUD_ENDOINT_SIZE),
    };
    *itf += 2;
    memcpy(dst, descriptor, TUD_MIDI_DESC_LEN);
    return TUD_MIDI_DESC_LEN;
  }
*/

  class midi_usb_device : public midi_udb_interface {
  protected:

    static void usb_device_task(midi_usb_device* me)
    {
      std::vector<uint8_t> rxData;
      midiEventPacket_t event;
      for (;;) {
        vTaskDelay(1);
        if (!_instance->isConnected()) {
          do {
            vTaskDelay(10);
          } while (!_instance->isConnected());
        }
        if (usb_midi.readPacket(&event)) {
          {
            std::lock_guard<std::mutex> lock(mutex_rx);
            do {
              uint8_t* ptr = reinterpret_cast<uint8_t*>(&event);
              _rx_data.insert(_rx_data.end(), ptr, ptr + 4);
            } while (usb_midi.readPacket(&event));
          }
          _instance->execTaskNotify();
        }
      }
    }

    static void usb_device_start_event(void* event_handler_arg,
                                    esp_event_base_t event_base,
                                    int32_t event_id,
                                    void* event_data)
    {
      _instance->setConnected(true);
    }

    static void usb_device_stop_event(void* event_handler_arg,
                                    esp_event_base_t event_base,
                                    int32_t event_id,
                                    void* event_data)
    {
      _instance->setConnected(false);
    }

  public:

    bool begin(void) override {
      USB.onEvent(ARDUINO_USB_STARTED_EVENT, usb_device_start_event);
      USB.onEvent(ARDUINO_USB_STOPPED_EVENT, usb_device_stop_event);
      USB.productName(_instance->getConfig().device_name);
      USB.manufacturerName("InstaChord Corp.");
/*
      tinyusb_enable_interface(USB_INTERFACE_MIDI, TUD_MIDI_DESC_LEN, kanplay_midi_descriptor);
      char serial_number[16];
      #if CONFIG_IDF_TARGET_ESP32S2 || CONFIG_IDF_TARGET_ESP32S3
      if (serial_number == "__MAC__") {
        uint8_t m[6];
        esp_efuse_mac_get_default(m);
        snprintf(serial_number, sizeof(serial_number), "%02X%02X%02X%02X%02X%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
      }
      #endif
      tinyusb_device_config_t tinyusb_device_config = {
        .vid = USB_ESPRESSIF_VID,
        .pid = 0x0002,
        .product_name = "KANTAN Play",
        .manufacturer_name = "InstaChord",
        .serial_number = serial_number,
        .fw_version = 0x0100,
        .usb_version = 0x0200,
        .usb_class = TUSB_CLASS_MISC,
        .usb_subclass = MISC_SUBCLASS_COMMON,
        .usb_protocol = MISC_PROTOCOL_IAD,
        .usb_attributes = TUSB_DESC_CONFIG_ATT_SELF_POWERED,
        .usb_power_ma = 500,
        .webusb_enabled = false,
        .webusb_url = ""
      };
      if (tinyusb_init(&tinyusb_device_config) == ESP_OK)
*/
      usb_midi.begin();
      if (USB.begin())
      {
        xTaskCreatePinnedToCore((TaskFunction_t)usb_device_task, "usb_device", 1024*3, this, kanplay_ns::def::system::task_priority_midi_sub, nullptr, kanplay_ns::def::system::task_cpu_midi_sub);
        return true;
      }
      return false;
    }

    void end(void) {
    }

    size_t getSendBufSize(void) override { return 64; }

    bool send(const std::vector<uint8_t>& data) override
    {
      if (!tud_midi_mounted()) {
        ESP_LOGI("", "MIDI not ready");
        return false;
      }
      midiEventPacket_t* packet;
      for (int i = 0; i < data.size(); i += 4) {
        packet = reinterpret_cast<midiEventPacket_t*>(const_cast<uint8_t*>(&data[i]));
        int retry = 4;
        while (!usb_midi.writePacket(packet) && --retry) {
          taskYIELD();
        }
      }
      return true;
      // return tud_midi_n_stream_write(0, 0, data.data(), data.size());
    }
  };
}

#endif


#if __has_include(<usb/usb_host.h>)
#include <usb/usb_host.h>

namespace midi_driver {

//----------------------------------------------------------------

  typedef void (*usb_host_enum_cb_t)(const usb_config_desc_t *config_desc);
  static usb_host_client_handle_t Client_Handle;
  static usb_device_handle_t Device_Handle;
  static bool isMIDI = false;
  static bool isHIDKeyboard = false;
  static bool isHIDGamepad = false;
  enum class hid_input_mode_t : uint8_t { none, keyboard, gamepad };
  static hid_input_mode_t hid_input_mode = hid_input_mode_t::none;
  struct usb_host_diagnostic_t {
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    uint8_t interface_class = 0;
    uint8_t interface_subclass = 0;
    uint8_t endpoint_count = 0;
    bool device_seen = false;
    bool midi_interface = false;
    int open_result = 0;
    int descriptor_result = 0;
    int claim_result = 0;
  };
  static usb_host_diagnostic_t host_diagnostic;
  static const size_t MIDI_IN_BUFFERS = 4;
  static usb_transfer_t *MIDIOut = NULL;
  static usb_transfer_t *MIDIIn[MIDI_IN_BUFFERS] = {NULL};
  static usb_transfer_t *HIDIn = NULL;

  static usb_intf_desc_t midi_host_interface;
  static usb_intf_desc_t hid_keyboard_interface;
  static usb_intf_desc_t hid_gamepad_interface;
  static uint8_t hid_keyboard_keys[6] = {};
  static uint8_t hid_gamepad_report[32] = {};
  static size_t hid_gamepad_report_size = 0;

  volatile static bool _tx_request_flip = false;
  volatile static bool _tx_process_flip = false;
  static void midi_transfer_cb(usb_transfer_t *transfer)
  {
    // ESP_LOGI("", "midi_transfer_cb context: %d", transfer->context);
    if (Device_Handle == transfer->device_handle) {
      if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && USB_EP_DESC_GET_EP_DIR(transfer)) {
        uint8_t *const p = transfer->data_buffer;
        {
          std::lock_guard<std::mutex> lock(mutex_rx);
          for (int i = 0; i + 4 <= transfer->actual_num_bytes; i += 4) {
            if ((p[i] + p[i+1] + p[i+2] + p[i+3]) == 0) break;
            _rx_data.insert(_rx_data.end(), p + i, p + i + 4);
            ESP_LOGI("", "midi: %02x %02x %02x %02x",
                p[i], p[i+1], p[i+2], p[i+3]);
          }
        }
        esp_err_t err = usb_host_transfer_submit(transfer);
        if (err != ESP_OK) {
          ESP_LOGI("", "usb_host_transfer_submit In fail: %x", err);
        }
        _instance->execTaskNotifyISR();
      }
      else {
        _tx_process_flip = _tx_request_flip;
      }
    }
  }

  static bool hid_key_in_report(const uint8_t* report, size_t length, uint8_t key)
  {
    if (key == 0 || length < 8) { return false; }
    for (size_t i = 2; i < std::min<size_t>(length, 8); ++i) {
      if (report[i] == key) { return true; }
    }
    return false;
  }

  static void queue_hid_keyboard_event(uint8_t key, bool pressed)
  {
    std::lock_guard<std::mutex> lock(mutex_hid_keyboard);
    // USBコールバックは短時間で戻し、アプリ側が次のupdateで処理する。
    const uint8_t next = (_hid_keyboard_event_head + 1) & 31;
    if (next == _hid_keyboard_event_tail) {
      _hid_keyboard_event_tail = (_hid_keyboard_event_tail + 1) & 31;
    }
    _hid_keyboard_events[_hid_keyboard_event_head] = uint16_t(key) | (uint16_t(pressed) << 8);
    _hid_keyboard_event_head = next;
  }

  static void queue_hid_gamepad_event(uint8_t code, bool pressed)
  {
    std::lock_guard<std::mutex> lock(mutex_hid_gamepad);
    const uint8_t next = (_hid_gamepad_event_head + 1) & 63;
    if (next == _hid_gamepad_event_tail) {
      _hid_gamepad_event_tail = (_hid_gamepad_event_tail + 1) & 63;
    }
    _hid_gamepad_events[_hid_gamepad_event_head] = uint16_t(code) | (uint16_t(pressed) << 8);
    _hid_gamepad_event_head = next;
  }

  static void hid_keyboard_transfer_cb(usb_transfer_t *transfer)
  {
    if (Device_Handle != transfer->device_handle) { return; }
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && transfer->actual_num_bytes >= 8) {
      const uint8_t* report = transfer->data_buffer;
      for (uint8_t key : hid_keyboard_keys) {
        if (key && !hid_key_in_report(report, transfer->actual_num_bytes, key)) {
          queue_hid_keyboard_event(key, false);
        }
      }
      for (size_t i = 2; i < 8; ++i) {
        uint8_t key = report[i];
        if (key && !hid_key_in_report(hid_keyboard_keys, sizeof(hid_keyboard_keys), key)) {
          queue_hid_keyboard_event(key, true);
        }
      }
      memcpy(hid_keyboard_keys, report + 2, sizeof(hid_keyboard_keys));
    }
    if (isHIDKeyboard && HIDIn == transfer) {
      transfer->num_bytes = transfer->data_buffer_size;
      usb_host_transfer_submit(transfer);
    }
  }

  static void hid_gamepad_transfer_cb(usb_transfer_t *transfer)
  {
    if (Device_Handle != transfer->device_handle) { return; }
    if (transfer->status == USB_TRANSFER_STATUS_COMPLETED && transfer->actual_num_bytes != 0) {
      const size_t length = std::min<size_t>(transfer->actual_num_bytes, sizeof(hid_gamepad_report));
      const uint8_t* report = transfer->data_buffer;
      if (hid_gamepad_report_size != 0) {
        // Windows互換パッドの標準的な入力レポートは先頭にX/Y等のアナログ軸を
        // 置く。先頭4バイトを対象外にし、後続のボタン/D-padビットだけを扱う。
        const size_t compare_length = std::min(length, hid_gamepad_report_size);
        for (size_t byte = 4; byte < compare_length; ++byte) {
          uint8_t changed = report[byte] ^ hid_gamepad_report[byte];
          while (changed) {
            const uint8_t bit = __builtin_ctz(changed);
            changed &= changed - 1;
            queue_hid_gamepad_event((uint8_t)(byte * 8 + bit), (report[byte] & (1u << bit)) != 0);
          }
        }
      }
      memcpy(hid_gamepad_report, report, length);
      hid_gamepad_report_size = length;
    }
    if (isHIDGamepad && HIDIn == transfer) {
      transfer->num_bytes = transfer->data_buffer_size;
      usb_host_transfer_submit(transfer);
    }
  }


  class midi_usb_host : public midi_udb_interface {
  public:
    bool begin(void) override {
      const usb_host_config_t config = {
        .skip_phy_setup = false,
        // クライアント登録前に自動列挙を始めず、機器側の起動と受信先の準備が
        // 完了してから明示的にルートポートを有効化する。
        .root_port_unpowered = true,
        .intr_flags = ESP_INTR_FLAG_LEVEL1,
        .enum_filter_cb = nullptr,
      };
      esp_err_t err = usb_host_install(&config);
      // ESP_LOGI("", "usb_host_install: %x", err);
      if (err != ESP_OK) { return false; }

      const usb_host_client_config_t client_config = {
        .is_synchronous = false,
        .max_num_event_msg = 5,
        .async = {
            .client_event_callback = usb_client_cb,
            .callback_arg = this
        }
      };
      err = usb_host_client_register(&client_config, &Client_Handle);
      // ESP_LOGI("", "usb_host_client_register: %x", err);
      if (err != ESP_OK) { return false; }

      xTaskCreatePinnedToCore((TaskFunction_t)usb_host_task, "usb_host", 1024*3, this, kanplay_ns::def::system::task_priority_midi_sub, nullptr, kanplay_ns::def::system::task_cpu_midi_sub);
      xTaskCreatePinnedToCore((TaskFunction_t)usb_client_task, "usb_client", 1024*3, this, kanplay_ns::def::system::task_priority_midi_sub + 1, nullptr, kanplay_ns::def::system::task_cpu_midi_sub);

      // USBホストの受信タスクを先に起動してから接続検出を開始する。古いMIDI
      // コントローラーでも、新規接続イベントを取り逃さずに列挙できる。
      vTaskDelay(pdMS_TO_TICKS(80));
      err = usb_host_lib_set_root_port_power(true);
      if (err != ESP_OK) { return false; }

      return true;
    }

    size_t getSendBufSize(void) override
    {
      if (MIDIOut) {
        return MIDIOut->data_buffer_size;
      }
      return 0;
    }

    bool send(const std::vector<uint8_t>& data) override
    {
      // ※ 前の転送が完了する前にMIDIOutを更新してしまうと、送信データが破損する。
      // そのため、転送が完了するまで待機する。
      while (isMIDIReady && (_tx_process_flip != _tx_request_flip)) {
        taskYIELD();
      }

      if (!isMIDIReady || MIDIOut == nullptr) {
        ESP_LOGI("", "MIDIOut is NULL or not ready");
        return false;
      }

      MIDIOut->num_bytes = data.size();
      memcpy(MIDIOut->data_buffer, data.data(), data.size());
      _tx_request_flip = !_tx_process_flip;
      auto err = usb_host_transfer_submit(MIDIOut);
      return (err == ESP_OK);
    }

  protected:

    static void usb_host_task(midi_usb_host* me)
    {
      // bool all_clients_gone = false;
      // bool all_dev_free = false;
      for (;;) {
        uint32_t event_flags;
        esp_err_t err = usb_host_lib_handle_events(pdMS_TO_TICKS(200), &event_flags);
        // 列挙途中はDevice_Handleがまだnullである。この状態を未接続と
        // 判定してポートを電源再投入すると、初期化の遅いUSB 1.1機器の
        // 列挙を毎回中断してしまう。再試行はESP-IDF内の列挙FSMに任せる。
#if 0
        if (err == ESP_OK) {
          if (event_flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) {
            // ESP_LOGI("", "No more clients");
            // isMIDIReady = false;
            // kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(kanplay_ns::def::command::midiport_info_t::mp_enabled);
            // all_clients_gone = true;
          }
          if (event_flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) {
            // ESP_LOGI("", "No more devices");
            // all_dev_free = true;
          }
        }
        else {
          if (err != ESP_ERR_TIMEOUT) {
            // ESP_LOGI("", "usb_host_lib_handle_events: %x flags: %x", err, event_flags);
          }
        }
#endif
      }
    }

    static void usb_client_task(midi_usb_host* me)
    {
      for (;;) {
        esp_err_t err = usb_host_client_handle_events(Client_Handle, portMAX_DELAY);
        if ((err != ESP_OK) && (err != ESP_ERR_TIMEOUT)) {
          // ESP_LOGI("", "usb_host_client_handle_events: %x", err);
        }
      }
    }


    static bool check_interface_desc_MIDI(const usb_intf_desc_t *intf)
    {
      // USB MIDI
      if ((intf->bInterfaceClass == USB_CLASS_AUDIO)
      && (intf->bInterfaceSubClass == 3) // MIDI_STREAMING
      && (intf->bNumEndpoints != 0))
      {
        return true;
      }
      return false;
    }

    static bool check_interface_desc_HIDKeyboard(const usb_intf_desc_t *intf)
    {
      return intf->bInterfaceClass == USB_CLASS_HID
          && intf->bInterfaceSubClass == 1  // Boot Interface
          && intf->bInterfaceProtocol == 1  // Keyboard
          && intf->bNumEndpoints != 0;
    }

    static bool check_interface_desc_HIDGamepad(const usb_intf_desc_t *intf)
    {
      // Windows対応の一般的なDirectInput系ゲームパッドは、HID report
      // protocol（subclass/protocol 0）として列挙される。Boot mouseや
      // keyboardはここで明確に除外する。
      return intf->bInterfaceClass == USB_CLASS_HID
          && intf->bInterfaceSubClass == 0
          && intf->bInterfaceProtocol == 0
          && intf->bNumEndpoints != 0;
    }

    static void prepare_endpoints(const void *p)
    {
      const usb_ep_desc_t *endpoint = (const usb_ep_desc_t *)p;
      esp_err_t err;

      const uint8_t transfer_type = endpoint->bmAttributes & USB_BM_ATTRIBUTES_XFERTYPE_MASK;
      const bool input = endpoint->bEndpointAddress & USB_B_ENDPOINT_ADDRESS_EP_DIR_MASK;
      // USB MIDI規格はBulkだが、旧型のクラス準拠機器にはInterrupt INを
      // 使う実装もある。受信だけは同じUSB Event Packetとして扱える。
      if (transfer_type != USB_BM_ATTRIBUTES_XFER_BULK
       && !(input && transfer_type == USB_BM_ATTRIBUTES_XFER_INT)) {
        ESP_LOGI("", "Not bulk endpoint: 0x%02x", endpoint->bmAttributes);
        return;
      }
      if (input) {
        for (int i = 0; i < MIDI_IN_BUFFERS; i++) {
          err = usb_host_transfer_alloc(endpoint->wMaxPacketSize, 0, &MIDIIn[i]);
          if (err != ESP_OK) {
            MIDIIn[i] = NULL;
            ESP_LOGI("", "usb_host_transfer_alloc In fail: %x", err);
          }
          else {
            MIDIIn[i]->device_handle = Device_Handle;
            MIDIIn[i]->bEndpointAddress = endpoint->bEndpointAddress;
            MIDIIn[i]->callback = midi_transfer_cb;
            MIDIIn[i]->context = (void *)i;
            MIDIIn[i]->num_bytes = endpoint->wMaxPacketSize;
            esp_err_t err = usb_host_transfer_submit(MIDIIn[i]);
            if (err != ESP_OK) {
              ESP_LOGI("", "usb_host_transfer_submit In fail: %x", err);
            }
          }
        }
      }
      else {
        err = usb_host_transfer_alloc(endpoint->wMaxPacketSize, 0, &MIDIOut);
        if (err != ESP_OK) {
          MIDIOut = NULL;
          ESP_LOGI("", "usb_host_transfer_alloc Out fail: %x", err);
          return;
        }
        ESP_LOGI("", "Out data_buffer_size: %d", MIDIOut->data_buffer_size);
        MIDIOut->device_handle = Device_Handle;
        MIDIOut->bEndpointAddress = endpoint->bEndpointAddress;
        MIDIOut->callback = midi_transfer_cb;
        MIDIOut->context = NULL;
    //    MIDIOut->flags |= USB_TRANSFER_FLAG_ZERO_PACK;
      }
      // コントローラーにはIN（機器→本体）だけを持つものもある。受信は
      // OUTエンドポイントを必要としないため、INだけで接続済みにする。
      isMIDIReady = MIDIIn[0] != NULL;
    }

    static void prepare_hid_keyboard_endpoint(const void *p)
    {
      const auto* endpoint = static_cast<const usb_ep_desc_t*>(p);
      if ((endpoint->bmAttributes & USB_BM_ATTRIBUTES_XFERTYPE_MASK) != USB_BM_ATTRIBUTES_XFER_INT
       || !(endpoint->bEndpointAddress & USB_B_ENDPOINT_ADDRESS_EP_DIR_MASK)
       || HIDIn != nullptr) { return; }
      if (usb_host_transfer_alloc(endpoint->wMaxPacketSize, 0, &HIDIn) != ESP_OK) {
        HIDIn = nullptr;
        return;
      }
      HIDIn->device_handle = Device_Handle;
      HIDIn->bEndpointAddress = endpoint->bEndpointAddress;
      HIDIn->callback = hid_input_mode == hid_input_mode_t::gamepad
        ? hid_gamepad_transfer_cb : hid_keyboard_transfer_cb;
      HIDIn->num_bytes = endpoint->wMaxPacketSize;
      if (usb_host_transfer_submit(HIDIn) != ESP_OK) {
        usb_host_transfer_free(HIDIn);
        HIDIn = nullptr;
      }
    }

    static void proc_config_desc(const usb_config_desc_t *config_desc)
    {
      const uint8_t *p = &config_desc->val[0];
      uint8_t bLength;
      enum class interface_kind_t : uint8_t { none, midi, hid_keyboard, hid_gamepad } interface_kind = interface_kind_t::none;
      for (int i = 0; i < config_desc->wTotalLength; i+=bLength, p+=bLength) {
        bLength = *p;
        if ((i + bLength) <= config_desc->wTotalLength) {
          const uint8_t bDescriptorType = *(p + 1);
          switch (bDescriptorType) {
            case USB_B_DESCRIPTOR_TYPE_INTERFACE:
              interface_kind = interface_kind_t::none;
              {
                auto intf = reinterpret_cast<const usb_intf_desc_t*>(p);
                // 最後に見つかった、エンドポイントを持つインターフェースを表示する。
                // Audio Control (EPなし) ではなく実データ用の構成を確認できる。
                if (intf->bNumEndpoints != 0) {
                  host_diagnostic.interface_class = intf->bInterfaceClass;
                  host_diagnostic.interface_subclass = intf->bInterfaceSubClass;
                  host_diagnostic.endpoint_count = intf->bNumEndpoints;
                }
                if (!isMIDI && check_interface_desc_MIDI(intf)) {
                  host_diagnostic.midi_interface = true;
                  midi_host_interface = *intf;
                  const esp_err_t claim = usb_host_interface_claim(Client_Handle, Device_Handle,
                      intf->bInterfaceNumber, intf->bAlternateSetting);
                  host_diagnostic.claim_result = claim;
                  if (claim == ESP_OK) {
                    isMIDI = true;
                    interface_kind = interface_kind_t::midi;
                  }
                } else if (hid_input_mode == hid_input_mode_t::keyboard
                        && !isHIDKeyboard && check_interface_desc_HIDKeyboard(intf)) {
                  hid_keyboard_interface = *intf;
                  if (usb_host_interface_claim(Client_Handle, Device_Handle,
                      intf->bInterfaceNumber, intf->bAlternateSetting) == ESP_OK) {
                    isHIDKeyboard = true;
                    interface_kind = interface_kind_t::hid_keyboard;
                  }
                } else if (hid_input_mode == hid_input_mode_t::gamepad
                        && !isHIDGamepad && check_interface_desc_HIDGamepad(intf)) {
                  hid_gamepad_interface = *intf;
                  if (usb_host_interface_claim(Client_Handle, Device_Handle,
                      intf->bInterfaceNumber, intf->bAlternateSetting) == ESP_OK) {
                    isHIDGamepad = true;
                    hid_gamepad_report_size = 0;
                    interface_kind = interface_kind_t::hid_gamepad;
                  }
                }
              }
              break;
            case USB_B_DESCRIPTOR_TYPE_ENDPOINT:
              if (interface_kind == interface_kind_t::midi && !isMIDIReady) {
                auto endpoint = reinterpret_cast<const usb_ep_desc_t*>(p);
                prepare_endpoints(endpoint);
              } else if (interface_kind == interface_kind_t::hid_keyboard
                      || interface_kind == interface_kind_t::hid_gamepad) {
                prepare_hid_keyboard_endpoint(p);
              }
              break;

            default:
            case USB_B_DESCRIPTOR_TYPE_DEVICE:
            case USB_B_DESCRIPTOR_TYPE_CONFIGURATION:
            case USB_B_DESCRIPTOR_TYPE_STRING:
            case USB_B_DESCRIPTOR_TYPE_DEVICE_QUALIFIER:
            case USB_B_DESCRIPTOR_TYPE_OTHER_SPEED_CONFIGURATION:
            case USB_B_DESCRIPTOR_TYPE_INTERFACE_POWER:
              break;
          }
        }
        else {
          return;
        }
      }
    }

    static void usb_client_cb(const usb_host_client_event_msg_t *event_msg, void *arg)
    {
      // midi_usb_host *me = static_cast<midi_usb_host *>(arg);

      esp_err_t err;
      switch (event_msg->event)
      {
        case USB_HOST_CLIENT_EVENT_NEW_DEV:
          // ESP_LOGI("", "New device address: %d", event_msg->new_dev.address);
          host_diagnostic = {};
          host_diagnostic.device_seen = true;
          err = usb_host_device_open(Client_Handle, event_msg->new_dev.address, &Device_Handle);
          host_diagnostic.open_result = err;
          if (err == ESP_OK) {
            host_diagnostic = {};
            usb_device_info_t dev_info;
            err = usb_host_device_info(Device_Handle, &dev_info);
            if (err == ESP_OK) {
              const usb_device_desc_t *dev_desc;
              err = usb_host_get_device_descriptor(Device_Handle, &dev_desc);
              host_diagnostic.descriptor_result = err;
              if (err == ESP_OK) {
                host_diagnostic.vendor_id = dev_desc->idVendor;
                host_diagnostic.product_id = dev_desc->idProduct;
                const usb_config_desc_t *config_desc;
                err = usb_host_get_active_config_descriptor(Device_Handle, &config_desc);
                if (err == ESP_OK) {
                  proc_config_desc(config_desc);
                }
              }
            }
          }
          break;

        case USB_HOST_CLIENT_EVENT_DEV_GONE:
          if (Device_Handle == event_msg->dev_gone.dev_hdl) {
            isMIDIReady = false;
            if (MIDIOut != nullptr) {
              if (MIDIOut->device_handle == event_msg->dev_gone.dev_hdl) {
                err = usb_host_transfer_free(MIDIOut);
                MIDIOut = nullptr;
              }
            }
            for (int i = 0; i < MIDI_IN_BUFFERS; i++) {
              if (MIDIIn[i] != nullptr) {
                if (MIDIIn[i]->device_handle == event_msg->dev_gone.dev_hdl) {
                  err = usb_host_transfer_free(MIDIIn[i]);
                  MIDIIn[i] = nullptr;
                }
              }
            }
            if (isMIDI) {
              isMIDI = false;
              err = usb_host_interface_release(Client_Handle, Device_Handle, midi_host_interface.bInterfaceNumber);
            }
            if (HIDIn != nullptr) {
              usb_host_transfer_free(HIDIn);
              HIDIn = nullptr;
            }
            if (isHIDKeyboard) {
              for (uint8_t key : hid_keyboard_keys) {
                if (key) { queue_hid_keyboard_event(key, false); }
              }
              memset(hid_keyboard_keys, 0, sizeof(hid_keyboard_keys));
              isHIDKeyboard = false;
              err = usb_host_interface_release(Client_Handle, Device_Handle, hid_keyboard_interface.bInterfaceNumber);
            }
            if (isHIDGamepad) {
              hid_gamepad_report_size = 0;
              isHIDGamepad = false;
              err = usb_host_interface_release(Client_Handle, Device_Handle, hid_gamepad_interface.bInterfaceNumber);
            }
            err = usb_host_device_close(Client_Handle, event_msg->dev_gone.dev_hdl);
            // ESP_LOGI("", "Device gone: %d", event_msg->dev_gone.device_handle);
            Device_Handle = nullptr;
          }
          else {
            // ESP_LOGI("", "Device gone, but not the one we are using: %d", event_msg->dev_gone.device_handle);
          }
          break;

        default:
          // ESP_LOGI("", "Unknown value %d", event_msg->event);
          break;
      }
      const bool input_ready = isMIDIReady
                            || ((isHIDKeyboard || isHIDGamepad) && HIDIn != nullptr);
      if (_instance->isConnected() != input_ready)
      {
        _instance->setConnected(input_ready);
      }
    }
  };
} // namespace midi_driver

#endif


namespace midi_driver {

MIDI_Transport_USB::~MIDI_Transport_USB()
{
  end();
}

bool MIDI_Transport_USB::begin(void)
{
  return true;
}

void MIDI_Transport_USB::end(void)
{
  // 現状、USBの動作は一度beginするとendできない。
  // (安全にUSB関連のリソースを解放する処理が実装できていないため)
}

void MIDI_Transport_USB::addMessage(const uint8_t* data, size_t length)
{
  if (_use_tx == false) {
    ESP_LOGI("", "tx not enabled");
    return;
  }

  // TODO:システムエクスクルーシブの送信には未対応。
  // 必要に応じて実装すること…。

  _tx_data.push_back(data[0] >> 4);
  _tx_data.insert(_tx_data.end(), data, data + 3);
  int remain = _midi_usb_instance->getSendBufSize() - _tx_data.size();
  if (remain - 4 <= 0) {
    sendFlush();
  }
}

bool MIDI_Transport_USB::sendFlush(void)
{
  if (_use_tx == false) {
    ESP_LOGI("", "MIDIOut is NULL or tx not enabled");
    return false;
  }
  if (_tx_data.empty()) {
    return true;
  }

  if (_midi_usb_instance->send(_tx_data))
  {
    _tx_data.clear();
    return true;
  }
  return false;
  
  // MIDIOut->num_bytes = _tx_data.size();
  // memcpy(MIDIOut->data_buffer, _tx_data.data(), _tx_data.size());
  // _tx_data.clear();
  // _tx_request_flip = !_tx_process_flip;
  // auto err = usb_host_transfer_submit(MIDIOut);
  // return (err == ESP_OK);
}

std::vector<uint8_t> MIDI_Transport_USB::read(void)
{
  std::vector<uint8_t> rxValueVec;
  std::lock_guard<std::mutex> lock(mutex_rx);
  if (!_rx_data.empty()) {

    static constexpr uint8_t cin_length_table[] = {
       0, 0, 2, 3, 3, 1, 2, 3,
       3, 3, 3, 3, 2, 2, 3, 1,
    };
    for (size_t i = 0; i + 4 <= _rx_data.size(); i += 4) {
      uint8_t cin = _rx_data[i] & 0x0f; // Code Index Number
      size_t len = cin_length_table[cin];
      if (len) {
        rxValueVec.insert(rxValueVec.end(), _rx_data.begin() + i + 1, _rx_data.begin() + i + 1 + len);
      }
    }
    _rx_data.clear();
  }
  return rxValueVec;
}

void MIDI_Transport_USB::setConnected(bool flg)
{
  _connected = flg;
  auto midiport_info = kanplay_ns::def::command::midiport_info_t::mp_off;
  if (_connected) {
    midiport_info = kanplay_ns::def::command::midiport_info_t::mp_connected;
  } else if (_use_tx || _use_rx) {
    midiport_info = kanplay_ns::def::command::midiport_info_t::mp_enabled;
  }
  kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(midiport_info);
}

void MIDI_Transport_USB::setUseTxRx(bool tx_enable, bool rx_enable)
{
  if (_use_tx == tx_enable && _use_rx == rx_enable) { return; }

  _instance = this;

  MIDI_Transport::setUseTxRx(tx_enable, rx_enable);
  // M5_LOGD("uart_midi:uart_set_pin: %d", err);

  if (!_is_begin && (tx_enable || rx_enable)) {
    _is_begin = true;

    if (_midi_usb_instance == nullptr) {
      if (_usb_mode == kanplay_ns::def::command::usb_mode_t::usb_device) {
        _midi_usb_instance = new midi_usb_device();
      } else {
        _midi_usb_instance = new midi_usb_host();
      }
    }
    _stack_ready = _midi_usb_instance->begin();
  }

  // VBUS制御側はmp_enabledをUSBスタック準備完了の合図として使う。
  // 先に有効通知すると、クライアント登録前にUSB機器が起動して接続変化を
  // 取り逃すことがあるため、begin()完了後にのみ有効化する。
  kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(
    (tx_enable || rx_enable) && _stack_ready
      ? kanplay_ns::def::command::midiport_info_t::mp_enabled
      : kanplay_ns::def::command::midiport_info_t::mp_off);
}

bool MIDI_Transport_USB::startHostForHID(void)
{
  if (_usb_mode != kanplay_ns::def::command::usb_mode_t::usb_host) { return false; }
  if (_is_begin) {
    kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(
      kanplay_ns::def::command::midiport_info_t::mp_enabled);
    return true;
  }
  hid_input_mode = hid_input_mode_t::keyboard;
  _instance = this;
  _is_begin = true;
  if (_midi_usb_instance == nullptr) {
    _midi_usb_instance = new midi_usb_host();
  }
  bool started = _midi_usb_instance->begin();
  _stack_ready = started;
  if (started) {
    // task_i2cはUSBポートが有効な間だけVBUSを供給する。HID専用利用も
    // MIDIと同様に有効状態として通知し、キーボードへ給電する。
    kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(
      kanplay_ns::def::command::midiport_info_t::mp_enabled);
  }
  return started;
}

bool MIDI_Transport_USB::startHostForHIDGamepad(void)
{
  if (_usb_mode != kanplay_ns::def::command::usb_mode_t::usb_host) { return false; }
  if (_is_begin) {
    return hid_input_mode == hid_input_mode_t::gamepad;
  }
  hid_input_mode = hid_input_mode_t::gamepad;
  _instance = this;
  _is_begin = true;
  if (_midi_usb_instance == nullptr) {
    _midi_usb_instance = new midi_usb_host();
  }
  const bool started = _midi_usb_instance->begin();
  _stack_ready = started;
  if (started) {
    kanplay_ns::system_registry->runtime_info.setMidiPortStateUSB(
      kanplay_ns::def::command::midiport_info_t::mp_enabled);
  }
  return started;
}

bool MIDI_Transport_USB::getHIDKeyboardEvent(uint8_t* usage, bool* pressed)
{
  if (usage == nullptr || pressed == nullptr) { return false; }
  std::lock_guard<std::mutex> lock(mutex_hid_keyboard);
  if (_hid_keyboard_event_head == _hid_keyboard_event_tail) { return false; }
  uint16_t event = _hid_keyboard_events[_hid_keyboard_event_tail];
  _hid_keyboard_event_tail = (_hid_keyboard_event_tail + 1) & 31;
  *usage = event & 0xFF;
  *pressed = (event >> 8) & 1;
  return true;
}

bool MIDI_Transport_USB::getHIDGamepadEvent(uint8_t* code, bool* pressed)
{
  if (code == nullptr || pressed == nullptr) { return false; }
  std::lock_guard<std::mutex> lock(mutex_hid_gamepad);
  if (_hid_gamepad_event_head == _hid_gamepad_event_tail) { return false; }
  const uint16_t event = _hid_gamepad_events[_hid_gamepad_event_tail];
  _hid_gamepad_event_tail = (_hid_gamepad_event_tail + 1) & 63;
  *code = event & 0xFF;
  *pressed = (event >> 8) & 1;
  return true;
}

bool MIDI_Transport_USB::setUSBMode(kanplay_ns::def::command::usb_mode_t mode)
{
  if (_usb_mode == mode) {
    return true; // 設定値の変更がない場合はtrueで終了
  }
  if (_is_begin) {
    return false; // begin済みなので設定変更できないのでfalseで終了
  }

  _usb_mode = mode;
  return true;
}

void MIDI_Transport_USB::getHostDiagnostic(uint16_t* vendor_id, uint16_t* product_id,
                                           uint8_t* interface_class, uint8_t* interface_subclass,
                                           uint8_t* endpoint_count, bool* device_seen,
                                           bool* midi_interface, int* open_result,
                                           int* descriptor_result, int* claim_result) const
{
  if (vendor_id) { *vendor_id = host_diagnostic.vendor_id; }
  if (product_id) { *product_id = host_diagnostic.product_id; }
  if (interface_class) { *interface_class = host_diagnostic.interface_class; }
  if (interface_subclass) { *interface_subclass = host_diagnostic.interface_subclass; }
  if (endpoint_count) { *endpoint_count = host_diagnostic.endpoint_count; }
  if (device_seen) { *device_seen = host_diagnostic.device_seen; }
  if (midi_interface) { *midi_interface = host_diagnostic.midi_interface; }
  if (open_result) { *open_result = host_diagnostic.open_result; }
  if (descriptor_result) { *descriptor_result = host_diagnostic.descriptor_result; }
  if (claim_result) { *claim_result = host_diagnostic.claim_result; }
}

//----------------------------------------------------------------

} // namespace midi_driver

#endif
