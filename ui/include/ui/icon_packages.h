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

#define UI_ICON_PACK_KIND_MENU   1u
#define UI_ICON_PACK_KIND_STATUS 2u

void ui_icon_packs_load(void);
unsigned ui_icon_packs_count(void);
bool ui_icon_packs_at(unsigned row, struct fw89_icon_theme *out);
bool ui_icon_packs_exists(const char *id);
int ui_icon_packs_preload(const char *id);
const lv_image_dsc_t *ui_icon_packs_image(const char *id, const char *key, unsigned size);
int ui_icon_packs_install(const char *path);
int ui_icon_packs_remove(const char *id);

unsigned ui_icon_packs_count_kind(unsigned kind);
bool ui_icon_packs_at_kind(unsigned kind, unsigned row, struct fw89_icon_theme *out);
bool ui_icon_packs_exists_kind(unsigned kind, const char *id);
int ui_icon_packs_preload_kind(unsigned kind, const char *id);
const lv_image_dsc_t *ui_icon_packs_image_kind(unsigned kind, const char *id,
        const char *key, unsigned size);
int ui_icon_packs_install_kind(unsigned kind, const char *path);
int ui_icon_packs_remove_kind(unsigned kind, const char *id);
