/* SPDX-License-Identifier: MIT */
#pragma once

#include "ui/core.h"
#include <fw89/icons_theme.h>

bool ui_icon_pack_exists(enum fw89_icon_group group, const char *id);
const char *ui_icon_selection(enum fw89_icon_group group);
const lv_image_dsc_t *ui_builtin_launcher(const char *id, const char *key, unsigned size,
        bool *mono);

#define UI_ICON_PACK_KIND_MENU   1u
#define UI_ICON_PACK_KIND_STATUS 2u

void ui_icon_packs_load(void);
unsigned ui_icon_packs_count(void);
bool ui_icon_packs_at(unsigned row, struct fw89_icon_theme *out);
bool ui_icon_packs_exists(const char *id);
int ui_icon_packs_preload(const char *id);
const lv_image_dsc_t *ui_icon_packs_image(const char *id, const char *key, unsigned size);
#define UI_ICON_FRAMES_MAX 12
struct ui_icon_animation {
	const lv_image_dsc_t *frames[UI_ICON_FRAMES_MAX];
	unsigned count, fps;
};
const lv_image_dsc_t *ui_icon_pack_image_for_ex(const char *pack, const char *id, bool compact,
        bool *mono);
bool ui_icon_pack_animation_for(const char *pack, const char *id, bool compact,
        struct ui_icon_animation *out, bool *mono);
int ui_icon_packs_install(const char *path);
int ui_icon_packs_remove(const char *id);

unsigned ui_icon_packs_count_kind(unsigned kind);
bool ui_icon_packs_at_kind(unsigned kind, unsigned row, struct fw89_icon_theme *out);
bool ui_icon_packs_exists_kind(unsigned kind, const char *id);
bool ui_icon_packs_path_kind(unsigned kind, const char *id, char *path, size_t len);
bool ui_icon_packs_info_kind(unsigned kind, const char *id, struct fw89_icon_theme_info *out);
int ui_icon_packs_preload_kind(unsigned kind, const char *id);
const lv_image_dsc_t *ui_icon_packs_image_kind(unsigned kind, const char *id,
        const char *key, unsigned size);
int ui_icon_packs_install_kind(unsigned kind, const char *path);
int ui_icon_packs_remove_kind(unsigned kind, const char *id);
