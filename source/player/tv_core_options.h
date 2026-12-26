// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>

// Disable persistence filters only when the core actually advertises an
// unfiltered value. Preserve the default for every unrelated core option.
static const char *tv_core_choice(const char *key, const char *choices)
{
    if (strcmp(key,"mgba_interframe_blending") &&
        strcmp(key,"genesis_plus_gx_lcd_filter") &&
        strcmp(key,"bsnes_blur_emulation")) return choices;
    for (const char *p=choices; *p;) {
        size_t n=strcspn(p,"|");
        if ((n==8 && !_strnicmp(p,"disabled",8)) ||
            (n==3 && !_strnicmp(p,"off",3)) ||
            (n==5 && !_strnicmp(p,"false",5)) ||
            (n==1 && *p=='0')) return p;
        if (!p[n]) break;
        p+=n+1;
    }
    return choices;
}
