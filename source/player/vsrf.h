// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>

int tv_open(const wchar_t *runner_folder);
void tv_motion_mode(int enabled);
int tv_publish(const uint8_t *bgra_960x540);
int tv_focused(void);
int tv_connected(void);
int tv_visible(void);
int tv_reader_seen(void);
int tv_lost_reader(void);
int tv_request_exit(void);
// PTV1 receiver order. Values are absolute, including zero for Off.
enum { TV_EV, TV_GLOW, TV_BRIGHT, TV_RES, TV_FPS, TV_PIP, TV_ZOOM, TV_MENUS,
       TV_REAR, TV_LOCK, TV_POWER, TV_ASPECT, TV_CRT, TV_OPTION_COUNT };
// Reads TV_OPTION_COUNT entries only while the receiver grants control.
int tv_read_options(int *values);
int tv_set_option(unsigned option, int value);
const wchar_t *tv_error(void);
void tv_close(void);
