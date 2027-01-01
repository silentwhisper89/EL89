/* SPDX-License-Identifier: MIT */
#pragma once

#include <lvgl.h>
#include <stdbool.h>
#include <stdint.h>

#include <fw89/system/theme.h>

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
void ui_theme_pack_activate_id(const char *scheme_id);
int ui_theme_pack_file_info(const char *path, struct fw89_theme_info *info, bool *handled);
int ui_theme_pack_install_to(const char *path, bool card, bool *handled);
int ui_theme_pack_install(const char *path, bool *handled);
void ui_theme_pack_remove_id(const char *scheme_id);
bool ui_theme_pack_active(void);
const lv_image_dsc_t *ui_theme_pack_image(enum ui_theme_pack_image which);
const lv_image_dsc_t *ui_theme_pack_wallpaper(void);
const lv_image_dsc_t *ui_theme_pack_selection(int32_t height);
/* Foreground for text on the focused row's selection image; false if no image. */
bool ui_theme_pack_selection_text(int32_t height, lv_color_t *out);
