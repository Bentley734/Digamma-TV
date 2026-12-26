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
const wchar_t *tv_error(void);
void tv_close(void);
