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
	uint8_t smoothing;
	lv_font_t *owner;
	lv_font_t view;
};

static struct face_slot slots[UI_T_COUNT];
static unsigned font_family;
static unsigned title_family;
static unsigned clock_family;
static unsigned text_size = FW89_FONT_TEXT_NORMAL;
static unsigned font_smoothing;

static unsigned role_family(enum ui_type role) {
	if ((role == UI_T_TITLE || role == UI_T_HEADLINE) && title_family)
		return title_family;
	if (role == UI_T_DISPLAY && clock_family)
		return clock_family;
	return font_family;
}

static struct face_slot *slot_for_view(const lv_font_t *font) {
	for (unsigned i = 0; i < UI_T_COUNT; i++)
		if (font == &slots[i].view)
			return &slots[i];
	return NULL;
}

static const void *mono_bitmap_proxy(lv_font_glyph_dsc_t *dsc, lv_draw_buf_t *buf) {
	struct face_slot *slot = slot_for_view(dsc->resolved_font);
	if (!slot || !slot->owner)
		return NULL;
	const void *ret = slot->owner->get_glyph_bitmap(dsc, buf);
	if (!ret)
		return NULL;
	lv_draw_buf_t *draw = (lv_draw_buf_t *)ret;
	if (draw->header.cf == LV_COLOR_FORMAT_A8 && draw->data) {
		for (uint32_t y = 0; y < draw->header.h; y++) {
			uint8_t *row = draw->data + y * draw->header.stride;
			for (uint32_t x = 0; x < draw->header.w; x++)
				row[x] = row[x] >= 128 ? 255 : 0;
		}
	}
	return ret;
}

const lv_font_t *ui_typeface(enum ui_type role, const lv_font_t *fallback) {
	if ((unsigned)role >= UI_T_COUNT)
		return fallback;
	struct face_slot *slot = &slots[role];
	unsigned family = role_family(role);
	unsigned smooth = font_smoothing;
	if (family >= FW89_FONT_COUNT)
		family = FW89_FONT_DEFAULT;
	if (smooth >= FW89_FONT_SMOOTH_COUNT)
		smooth = FW89_FONT_SMOOTH_GRAY;
	if (slot->family == family && slot->smoothing == smooth) {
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
	slot->smoothing = (uint8_t)smooth;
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
	if (smooth == FW89_FONT_SMOOTH_MONO)
		slot->view.get_glyph_bitmap = mono_bitmap_proxy;
	return &slot->view;
}

static const struct fw89_setting font_keys[] = {
        {1, FW89_SETTING_INT, "family", 0, FW89_FONT_COUNT - 1, 0, NULL},
        {2, FW89_SETTING_INT, "text_size", 0, FW89_FONT_TEXT_SIZE_COUNT - 1,
         FW89_FONT_TEXT_NORMAL, NULL},
        {3, FW89_SETTING_INT, "title_family", 0, FW89_FONT_COUNT - 1, 0, NULL},
        {4, FW89_SETTING_INT, "clock_family", 0, FW89_FONT_COUNT - 1, 0, NULL},
        {5, FW89_SETTING_INT, "smoothing", 0, FW89_FONT_SMOOTH_COUNT - 1,
         FW89_FONT_SMOOTH_GRAY, NULL},
};
static const struct fw89_settings_def font_def = {
        .name = "ui-font", .version = 1, .keys = font_keys, .count = 5};

void ui_font_restore(void) {
	fw89_settings *st = fw89_settings_open(&font_def);
	if (!st)
		return;
	int32_t value = fw89_settings_get_int(st, 1);
	if (value >= 0 && value < FW89_FONT_COUNT)
		font_family = (unsigned)value;
	value = fw89_settings_get_int(st, 2);
	if (value >= 0 && value < FW89_FONT_TEXT_SIZE_COUNT)
		text_size = (unsigned)value;
	value = fw89_settings_get_int(st, 3);
	if (value >= 0 && value < FW89_FONT_COUNT)
		title_family = (unsigned)value;
	value = fw89_settings_get_int(st, 4);
	if (value >= 0 && value < FW89_FONT_COUNT)
		clock_family = (unsigned)value;
	value = fw89_settings_get_int(st, 5);
	if (value >= 0 && value < FW89_FONT_SMOOTH_COUNT)
		font_smoothing = (unsigned)value;
	fw89_settings_close(st);
}

static int font_store(uint16_t id, int32_t value) {
	fw89_settings *st = fw89_settings_open(&font_def);
	if (!st)
		return -errno ? -errno : -EIO;
	int rc = fw89_settings_set_int(st, id, value);
	fw89_settings_close(st);
	return rc;
}

unsigned fw89_font_selected(void) {
	return font_family;
}

int fw89_font_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	font_family = family;
	int rc = font_store(1, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned fw89_font_title_selected(void) {
	return title_family;
}

int fw89_font_title_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	title_family = family;
	int rc = font_store(3, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned fw89_font_clock_selected(void) {
	return clock_family;
}

int fw89_font_clock_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	clock_family = family;
	int rc = font_store(4, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned fw89_font_text_size(void) {
	return text_size;
}

int fw89_font_text_size_set(unsigned size) {
	if (size >= FW89_FONT_TEXT_SIZE_COUNT)
		return -EINVAL;
	text_size = size;
	int rc = font_store(2, (int32_t)size);
	ui_rebuild_all();
	return rc;
}

unsigned fw89_font_smoothing_selected(void) {
	return font_smoothing;
}

int fw89_font_smoothing_set(unsigned mode) {
	if (mode >= FW89_FONT_SMOOTH_COUNT)
		return -EINVAL;
	font_smoothing = mode;
	int rc = font_store(5, (int32_t)mode);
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
