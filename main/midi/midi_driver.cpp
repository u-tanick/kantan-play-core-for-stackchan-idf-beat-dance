// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

#include "midi_driver.hpp"

namespace midi_driver {

//-------------------------------------------------------------------------

// MIDI ステータスバイトに基づいてデータバイトの長さを取得
// エラー時は -1 を返す
static int getDataByteLength(uint8_t status) {
  if (status < 0x80) { return -1; }
  static constexpr const uint8_t dataByteLengths_0x80_0xE0[] = {
    2, // 0x80 Note Off
    2, // 0x90 Note On
    2, // 0xA0 Polyphonic Key Pressure
    2, // 0xB0 Control Change
    1, // 0xC0 Program Change
    1, // 0xD0 Channel Pressure
    2, // 0xE0 Pitch Bend Change
    0 // 0xF0 System Common Message
  };
  if (status < 0xF0) return dataByteLengths_0x80_0xE0[(status >> 4) - 8];
  static constexpr const int8_t dataByteLengths_0xF0[] = {
    0, // 0xF0 System Exclusive
    1, // 0xF1 System Common
    2, // 0xF2 Song Position Pointer
    1, // 0xF3 Song Select
    0, // 0xF4 Undefined
    0, // 0xF5 Undefined
    0, // 0xF6 Tune Request
    0, // 0xF7 End of System Exclusive
    0, // 0xF8 Timing Clock
    0, // 0xF9 Undefined
    0, // 0xFA Start
    0, // 0xFB Continue
    0, // 0xFC Stop
    0, // 0xFD Undefined
    0, // 0xFE Active Sensing
    0  // 0xFF System Reset
  };
  status &= 0x0F;
  return dataByteLengths_0xF0[status];
}

void MIDIDriver::sendMessage(uint8_t status_byte, uint8_t data1, uint8_t data2)
{
  uint8_t data[3] = { status_byte, data1, data2 };
  size_t dataByteLength = getDataByteLength(status_byte);
  _transport->addMessage(data, dataByteLength + 1);
/*
if (_send_data.size() >= _send_buffer_size - 3) {
  sendFlush();
}
if (_send_runningStatus != status_byte) {
  _send_runningStatus = status_byte;
  sendFlush();
  _send_data.push_back(status_byte);
}
size_t dataByteLength = getDataByteLength(status_byte);
if (dataByteLength > 0) {
  _send_data.push_back(data1);
  if (dataByteLength > 1) {
    _send_data.push_back(data2);
  }
}
*/
}
/*
void MIDI_Encoder::pushMessage(const MIDI_Message& message)
{
  if (_runningStatus != message.status) {
    _runningStatus = message.status;
    _data.push_back(message.status);
  }
  size_t dataByteLength = getDataByteLength(message.status);
  if (dataByteLength > 0) {
    _data.insert(_data.end(), message.data.begin(), message.data.begin() + dataByteLength);
  }
}

void MIDI_Encoder::pushMessage(uint8_t status_byte, uint8_t data1, uint8_t data2)
{
  if (_runningStatus != status_byte) {
    _runningStatus = status_byte;
    _data.push_back(status_byte);
  }
  size_t dataByteLength = getDataByteLength(status_byte);
  if (dataByteLength > 0) {
    _data.push_back(data1);
    if (dataByteLength > 1) {
      _data.push_back(data2);
    }
  }
}
//*/
bool MIDI_Decoder::popMessage(MIDI_Message* message)
{
  // An interrupted message is discarded at the next non-realtime status.
  // Keep scanning so a valid event already in this buffer needs no new IRQ.
  size_t start = 0;
  while (start < _data.size()) {
    const uint8_t first = _data[start];
    const bool explicit_status = first >= 0x80;
    if (!explicit_status && !_runningStatus) { ++start; continue; }
    const uint8_t status = explicit_status ? first : _runningStatus;
    if (status < 0xF8) {
      _runningStatus = status < 0xF0 ? status : 0;
    }
    const size_t begin = start + explicit_status;
    const bool sysex = status == 0xF0;
    const size_t end = sysex ? _data.size() : begin + getDataByteLength(status);
    size_t pos = begin;
    while (pos < end && pos < _data.size() && _data[pos] < 0x80) { ++pos; }
    if (pos == _data.size() && (sysex || pos < end)) { break; }
    if (pos < end) {
      if (_data[pos] >= 0xF8) {
        // Real-time bytes can occur even between a note and its velocity.
        // Remove only that byte and keep the incomplete event for next time.
        message->status = _data[pos];
        message->data.clear();
        _data.erase(_data.begin() + pos);
        if (start) { _data.erase(_data.begin(), _data.begin() + start); }
        return true;
      }
      if (!sysex) { start = pos; continue; }
      // Preserve the existing separate End Of Exclusive event.
    }
    message->status = status;
    message->data.assign(_data.begin() + begin, _data.begin() + pos);
    _data.erase(_data.begin(), _data.begin() + pos);
    return true;
  }
  if (start) { _data.erase(_data.begin(), _data.begin() + start); }
  return false;
}

//-------------------------------------------------------------------------

} // namespace midi_driver;
