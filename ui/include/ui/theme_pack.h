/* SPDX-License-Identifier: MIT */
#pragma once

#include <lvgl.h>
#include <stdint.h>

enum ui_theme_pack_image {
	UI_TP_WALLPAPER,
	UI_TP_BODY,
	UI_TP_HEADER,
	UI_TP_STATUS,
	UI_TP_SOFTKEY,
	UI_TP_SELECTION1,
	UI_TP_SELECTION2,
	UI_TP_SELECTION3,
	UI_TP_COUNT
};

void ui_theme_pack_activate(const char *scheme_path);
bool ui_theme_pack_active(void);
const lv_image_dsc_t *ui_theme_pack_image(enum ui_theme_pack_image which);
const lv_image_dsc_t *ui_theme_pack_wallpaper(void);
const lv_image_dsc_t *ui_theme_pack_selection(int32_t height);
/* Foreground for text on the focused row's selection image; false if no image. */
bool ui_theme_pack_selection_text(int32_t height, lv_color_t *out);
