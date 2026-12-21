// SPDX-License-Identifier: MIT
// Copyright (c) 2025 InstaChord Corp.

#include <M5Unified.h>

#include "menu_data.hpp"
#include "file_manage.hpp"
#include "chord_assignment.hpp"
#include "sequencer_external.hpp"
#include "task_midi.hpp"
#include <atomic>

namespace kanplay_ns {
//-------------------------------------------------------------------------
// extern instance
menu_control_t menu_control;

static std::string _title_text_buffer;
static std::string _tmp_filename;
static int _input_number_result;
// Only the operator task changes the capture session. The commander task reads
// this flag before translating physical controls into menu/play commands.
static std::atomic<bool> _control_capture_active { false };
static menu_item_ptr _control_capture_item = nullptr;
static std::atomic<bool> _mapping_editor_open { false };

static menu_item_ptr_array getMenuArray(def::menu_category_t category);

#include "menu_data/menu_data_base.inl"
#include "menu_data/menu_data_system.inl"
#include "menu_data/menu_data_part.inl"
#include "menu_data/menu_data_file.inl"
#include "menu_data/menu_data_midi.inl"
#include "menu_data/menu_data_arrays.inl"

bool menu_control_t::isControlCaptureActive(void) const
{
  return _control_capture_active.load();
}

bool menu_control_t::isMappingEditorOpen(void) const { return _mapping_editor_open.load(); }

void menu_control_t::captureInput(input_learn_source_t source, uint8_t index)
{
  if (_control_capture_item != nullptr) { _control_capture_item->captureInput(source, index); }
}

void menu_control_t::captureInternalControl(uint8_t control)
{
  if (_control_capture_item != nullptr) {
    _control_capture_item->captureInternalControl(control);
  }
}

void menu_control_t::serviceControlCapture(void)
{
  if (_control_capture_item == nullptr) { return; }
  if (!system_registry->runtime_info.getGuiFlag_Menu()
   || system_registry->menu_status.getCurrentMenuID() != _control_capture_item->getMenuID()
   || system_registry->menu_status.getMenuCategory() != uint8_t(_control_capture_item->getCategory())) {
    _mapping_editor_open.store(false);
    _control_capture_active.store(false);
    _control_capture_item = nullptr;
    return;
  }
  _control_capture_item->serviceControlCapture();
}

//-------------------------------------------------------------------------
}; // namespace kanplay_ns
