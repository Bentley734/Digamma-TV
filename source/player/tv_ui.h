// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "vsrf.h"
enum { TAB_EMULATION, TAB_PICTURE, TAB_SHARED };
enum { VISIBLE_ROWS=8 };
struct tv_ui {
    int page; // 0 library or empty, 1 tools, 2 settings
    int section; // 0 All, 1 GB, 2 GBC, 3 GBA, 4 NES, 5 SNES, 6 Genesis
    int counts[7];
    int count, index;
    const char *games[256]; // UTF-8 relative keys
    int systems[256], resume[256]; // 1..6 and quick-state bool
    int tool, volume, has_save; // 0 Resume, 1 Save, 2 Load, 3 Volume, 4 Settings, 5 Library, 6 Exit
    int save_slot; // manual slots 1..3 only. Slot 0 is reserved for Quick Resume.
    const char *message, *core; // optional, UTF-8
    int boxart; // library only, 0 cartridge labels (default), 1 box art
    int settings_tab, settings_row, settings_count, settings_game;
    int shared_available, shared[TV_OPTION_COUNT];
    const wchar_t *settings_labels[TV_OPTION_COUNT];
    wchar_t settings_values[TV_OPTION_COUNT][40], settings_hint[128];
};
// A color reference drawn from the selected system's built-in display case.
void tv_sample(uint8_t *rgba, int w, int h, int sys);
// 960 x 540 top-down BGRA, prefilled with current game for tools.
void tv_render(uint32_t *bgra, const struct tv_ui *ui);
void tv_shutdown_ui(void);
