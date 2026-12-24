/* SPDX-License-Identifier: MIT */
/*
 * The 7cmOS UI font families, rendered by LVGL's TinyTTF. The generated bitmap fonts of
 * the active theme remain the fallback: a role without a selected TTF family, a missing
 * glyph or a failed TTF load draws exactly as before.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <fw89/font.h>
#include <fw89/settings.h>
#include <include/lvgl/font/lv_tiny_ttf.h>

#include "ui/core.h"

#define EMBED(sym, path) \
	__asm__(".pushsection .rodata\n.balign 4\n" #sym ":\n.incbin \"" FACE_DIR "/" path "\"\n" \
	        #sym "_end:\n.popsection"); \
	extern const unsigned char sym[], sym##_end[]
#define PAIR(name) \
	EMBED(name##_regular, #name "-400.ttf"); \
	EMBED(name##_strong, #name "-600.ttf")
PAIR(roboto);
PAIR(opensans);
EMBED(ubuntu_regular, "ubuntu-400.ttf");
EMBED(ubuntu_strong, "ubuntu-700.ttf");
EMBED(siemens, "siemens.ttf");

struct blob {
	const unsigned char *start, *end;
};

#define BLOB(name) {name, name##_end}

static const struct blob files[FW89_FONT_COUNT][2] = {
	[FW89_FONT_ROBOTO] = {BLOB(roboto_regular), BLOB(roboto_strong)},
	[FW89_FONT_OPEN_SANS] = {BLOB(opensans_regular), BLOB(opensans_strong)},
	[FW89_FONT_SIEMENS] = {BLOB(siemens), BLOB(siemens)},
	[FW89_FONT_UBUNTU] = {BLOB(ubuntu_regular), BLOB(ubuntu_strong)},
};

static const uint8_t sizes[UI_T_COUNT] = {
	[UI_T_CAPTION] = UI_TYPE_CAPTION_SIZE,
	[UI_T_CAPTION_STRONG] = UI_TYPE_CAPTION_STRONG_SIZE,
	[UI_T_BODY] = UI_TYPE_BODY_SIZE,
	[UI_T_BODY_STRONG] = UI_TYPE_BODY_STRONG_SIZE,
	[UI_T_TITLE] = UI_TYPE_TITLE_SIZE,
	[UI_T_HEADLINE] = UI_TYPE_HEADLINE_SIZE,
	[UI_T_DISPLAY] = UI_TYPE_DISPLAY_SIZE,
};

struct face_slot {
	unsigned family;
	lv_font_t *owner;
	lv_font_t view;
};

static struct face_slot slots[UI_T_COUNT];
static unsigned font_family;

const lv_font_t *ui_typeface(enum ui_type role, const lv_font_t *fallback) {
	if ((unsigned)role >= UI_T_COUNT)
		return fallback;
	struct face_slot *slot = &slots[role];
	unsigned family = font_family;
	if (family >= FW89_FONT_COUNT)
		family = FW89_FONT_DEFAULT;
	if (slot->family == family) {
		if (!family)
			return fallback;
		if (slot->owner)
			return &slot->view;
	}
	if (slot->owner) {
		lv_tiny_ttf_destroy(slot->owner);
		slot->owner = NULL;
	}
	slot->family = family;
	if (!family)
		return fallback;
	bool strong = role == UI_T_CAPTION_STRONG || role == UI_T_BODY_STRONG ||
	              role == UI_T_TITLE || role == UI_T_HEADLINE || role == UI_T_DISPLAY;
	unsigned px = sizes[role];
	if (family == FW89_FONT_SIEMENS)
		px = px <= 16 ? px : px == 17 ? 20 : px == 22 ? 26 : 64;
	else if (role == UI_T_DISPLAY)
		px = 54;
	struct blob file = files[family][strong ? 1 : 0];
	size_t len = (uintptr_t)file.end - (uintptr_t)file.start;
	if (!file.start || !file.end || !len) {
		slot->family = FW89_FONT_DEFAULT;
		return fallback;
	}
	slot->owner = lv_tiny_ttf_create_data_ex(file.start, len, (int32_t)px,
	        LV_FONT_KERNING_NORMAL, role == UI_T_DISPLAY ? 16 : 64);
	if (!slot->owner) {
		slot->family = FW89_FONT_DEFAULT;
		return fallback;
	}
	slot->view = *slot->owner;
	slot->view.line_height = fallback->line_height;
	slot->view.base_line = fallback->base_line;
	slot->view.fallback = fallback;
	return &slot->view;
}

static const struct fw89_setting font_keys[] = {
        {1, FW89_SETTING_INT, "family", 0, FW89_FONT_COUNT - 1, 0, NULL},
};
static const struct fw89_settings_def font_def = {
        .name = "ui-font", .version = 1, .keys = font_keys, .count = 1};

void ui_font_restore(void) {
	fw89_settings *st = fw89_settings_open(&font_def);
	if (!st)
		return;
	int32_t value = fw89_settings_get_int(st, 1);
	if (value >= 0 && value < FW89_FONT_COUNT)
		font_family = (unsigned)value;
	fw89_settings_close(st);
}

unsigned fw89_font_selected(void) {
	return font_family;
}

int fw89_font_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	font_family = family;
	int rc = 0;
	fw89_settings *st = fw89_settings_open(&font_def);
	if (!st)
		rc = -errno ? -errno : -EIO;
	else {
		rc = fw89_settings_set_int(st, 1, (int32_t)family);
		fw89_settings_close(st);
	}
	ui_rebuild_all();
	return rc;
}

const char *fw89_font_name(unsigned family) {
	static const char *const labels[FW89_FONT_COUNT] = {
	        "settings.font_default",
	        "settings.font_roboto",
	        "settings.font_open_sans",
	        "settings.font_siemens",
	        "settings.font_ubuntu",
	};
	return family < FW89_FONT_COUNT ? ui_tr(labels[family]) : "";
}
