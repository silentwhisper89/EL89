/* SPDX-License-Identifier: MIT */
#pragma once

#include "ui/core.h"
#include <fw89/icons_theme.h>

#define UI_SIEMENS_SUBJECTS "builtin.menu-siemens"

bool ui_icon_pack_exists(enum fw89_icon_group group, const char *id);
const char *ui_icon_selection(enum fw89_icon_group group);
const lv_image_dsc_t *ui_siemens_icon(const char *key, unsigned size);
const lv_image_dsc_t *ui_builtin_launcher(const char *id, const char *key, unsigned size,
        bool *mono);
