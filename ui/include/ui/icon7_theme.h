/* SPDX-License-Identifier: MIT */
/* The 7cmOS icon groups EL89 draws: system glyph overrides and status-bar icons. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/core.h"
#include <fw89/icons_theme.h>

/* The picture of an FW89 icon from the selected 7c system/status pack, or NULL. */
const lv_image_dsc_t *ui_icon7_system_image(uint16_t icon, unsigned size, bool *mono);
const lv_image_dsc_t *ui_icon7_status_image(uint16_t icon, unsigned size, bool *mono);
/* The same from an explicit pack id (for the pack preview). */
const lv_image_dsc_t *ui_icon7_system_image_for(const char *pack, uint16_t icon, unsigned size,
        bool *mono);
const lv_image_dsc_t *ui_icon7_status_image_for(const char *pack, uint16_t icon, unsigned size,
        bool *mono);
