/* SPDX-License-Identifier: MIT */
/* Early EL89 selector style (the flat / convex relief setting). System API. */
#pragma once

#include <stdbool.h>

bool fw89_style_relief(void);
int fw89_style_set_relief(bool on);

/* Old status bar background mode: automatic, transparent, translucent, gradient, solid. */
unsigned fw89_statusbar_bg_count(void);
unsigned fw89_statusbar_bg_selected(void);
int fw89_statusbar_bg_select(unsigned index);
