/* SPDX-License-Identifier: MIT */
/* Installed .7cicons icon packs and their pictures. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/core.h"
#include "ui/icon7_pack.h"
#include <fw89/icons_theme.h>

#define UI_ICON7_FRAMES_MAX 12

struct icon7_animation {
	const lv_image_dsc_t *frames[UI_ICON7_FRAMES_MAX];
	unsigned count, fps;
	bool mono;
};

/* Rescans the icons package's pictures and /data/Icons7. */
void icon7_reload(void);
/* Drops every decoded picture: a package write may replace the files. */
void icon7_forget_all_images(void);

unsigned icon7_count(void);
bool icon7_at(unsigned row, struct fw89_icon_theme *out);
bool icon7_exists(const char *id);
bool icon7_mono(const char *id);
int icon7_preload(const char *id);

unsigned icon7_count_group(enum icon7_group group);
bool icon7_at_group(enum icon7_group group, unsigned row, struct fw89_icon_theme *out);
bool icon7_exists_group(enum icon7_group group, const char *id);
bool icon7_path_group(enum icon7_group group, const char *id, char *path, size_t len);
bool icon7_builtin_id(const char *id);
bool icon7_mono_group(enum icon7_group group, const char *id);
int icon7_preload_group(enum icon7_group group, const char *id);

/* The largest still picture among keys, up to max pixels; max 0 means any size. */
const lv_image_dsc_t *icon7_image(const char *id, const char *const *keys, unsigned nkeys,
        unsigned max, bool *mono);
const lv_image_dsc_t *icon7_image_group(enum icon7_group group, const char *id,
        const char *const *keys, unsigned nkeys, unsigned max, bool *mono);
/* The first animation among keys, up to max pixels; false if there is none. */
bool icon7_animation(const char *id, const char *const *keys, unsigned nkeys, unsigned max,
        struct icon7_animation *out);
bool icon7_animation_group(enum icon7_group group, const char *id, const char *const *keys,
        unsigned nkeys, unsigned max, struct icon7_animation *out);

int icon7_install(const char *path);
int icon7_install_group(enum icon7_group group, const char *path);
int icon7_remove(const char *id);
int icon7_remove_group(enum icon7_group group, const char *id);
