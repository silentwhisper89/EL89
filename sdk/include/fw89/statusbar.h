/* SPDX-License-Identifier: MIT */
/* Early EL89 style and status-bar customisation. */
#pragma once

#include <stdbool.h>

/* The legacy flat/gloss relief style (SDK 0.81). */
bool fw89_style_relief(void);
int fw89_style_set_relief(bool on);

/* Status-bar signal/battery artwork sets (SDK 0.81). */
unsigned fw89_statusbar_icon_count(void);
unsigned fw89_statusbar_icon_selected(void);
int fw89_statusbar_icon_select(unsigned index);

/* Status-bar background: auto, transparent, translucent, gradient, solid (SDK 0.81). */
unsigned fw89_statusbar_bg_count(void);
unsigned fw89_statusbar_bg_selected(void);
int fw89_statusbar_bg_select(unsigned index);
