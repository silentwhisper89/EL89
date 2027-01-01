/* SPDX-License-Identifier: MIT */
/*
 * The 7cmOS UI font families. The TTFs are no longer embedded: the typeface reads
 * /data/Fonts/<family>.ttf, which .el89font packs install. Legacy options (no hinting,
 * grayscale) use LVGL TinyTTF; hinting and monochrome smoothing use FreeType. The generated
 * bitmap fonts of the active theme remain the fallback for every missing file or glyph.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fw89/system/legacy_fonts.h>
#include <fw89/settings.h>
#include <include/lvgl/font/lv_tiny_ttf.h>

#include "ui/core.h"
#include "ui/font_pack.h"
#include "font_lvgl.h"

#define FONT_MAX_FILE  (2u * 1024u * 1024u)
#define FONT_CACHE_MAX 8u

struct cached_font {
	char name[32];
	uint8_t *data;
	size_t size;
};

static struct cached_font cached[FONT_CACHE_MAX];
static unsigned cached_count;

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
	uint8_t hinting;
	lv_font_t *owner;
	struct ui_ft_face *ft;
	lv_font_t view;
};

static struct face_slot slots[UI_T_COUNT];
static unsigned font_family;
static unsigned title_family;
static unsigned clock_family;
static unsigned text_size = FW89_FONT_TEXT_NORMAL;
static unsigned font_smoothing;
static unsigned font_hinting;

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

static bool ttf_magic(const uint8_t *data, size_t len) {
	if (len < 4)
		return false;
	return (data[0] == 0 && data[1] == 1 && data[2] == 0 && data[3] == 0) ||
	       !memcmp(data, "OTTO", 4) || !memcmp(data, "true", 4) ||
	       !memcmp(data, "ttcf", 4);
}

static uint8_t *font_load(const char *name, size_t *len) {
	for (unsigned i = 0; i < cached_count; i++)
		if (!strcmp(cached[i].name, name)) {
			*len = cached[i].size;
			return cached[i].data;
		}
	if (cached_count >= FONT_CACHE_MAX)
		return NULL;
	int fd = -1;
	char path[128];
	if (snprintf(path, sizeof(path), "/data/Fonts/%s", name) < (int)sizeof(path))
		fd = open(path, O_RDONLY);
	if (fd < 0 && snprintf(path, sizeof(path), "/card/Fonts/%s", name) < (int)sizeof(path))
		fd = open(path, O_RDONLY);
	if (fd < 0)
		return NULL;
	struct stat st;
	if (fstat(fd, &st) < 0 || st.st_size <= 0 || (uintmax_t)st.st_size > FONT_MAX_FILE) {
		close(fd);
		return NULL;
	}
	size_t size = (size_t)st.st_size;
	uint8_t *data = malloc(size);
	if (!data) {
		close(fd);
		return NULL;
	}
	size_t got = 0;
	while (got < size) {
		ssize_t r = read(fd, data + got, size - got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			free(data);
			close(fd);
			return NULL;
		}
		if (!r) {
			free(data);
			close(fd);
			return NULL;
		}
		got += (size_t)r;
	}
	close(fd);
	if (!ttf_magic(data, size)) {
		free(data);
		return NULL;
	}
	struct cached_font *c = &cached[cached_count++];
	snprintf(c->name, sizeof(c->name), "%s", name);
	c->data = data;
	c->size = size;
	*len = size;
	return data;
}

static void font_cache_clear(void) {
	for (unsigned i = 0; i < cached_count; i++)
		free(cached[i].data);
	memset(cached, 0, sizeof(cached));
	cached_count = 0;
}

void ui_font_refresh(void) {
	for (unsigned i = 0; i < UI_T_COUNT; i++) {
		if (slots[i].ft) {
			ui_ft_destroy(slots[i].ft);
			slots[i].ft = NULL;
		}
		if (slots[i].owner) {
			lv_tiny_ttf_destroy(slots[i].owner);
			slots[i].owner = NULL;
		}
		slots[i].family = ~0u;
		slots[i].smoothing = 0xff;
		slots[i].hinting = 0xff;
	}
	font_cache_clear();
}

const lv_font_t *ui_typeface(enum ui_type role, const lv_font_t *fallback) {
	if ((unsigned)role >= UI_T_COUNT)
		return fallback;
	struct face_slot *slot = &slots[role];
	unsigned family = role_family(role);
	unsigned smooth = font_smoothing;
	unsigned hint = font_hinting;
	if (family >= FW89_FONT_COUNT)
		family = FW89_FONT_DEFAULT;
	if (smooth >= FW89_FONT_SMOOTH_COUNT)
		smooth = FW89_FONT_SMOOTH_GRAY;
	if (hint >= FW89_FONT_HINT_COUNT)
		hint = FW89_FONT_HINT_OFF;
	if (slot->family == family && slot->smoothing == smooth && slot->hinting == hint) {
		if (!family)
			return fallback;
		if (slot->ft || slot->owner)
			return &slot->view;
	}
	if (slot->ft) {
		ui_ft_destroy(slot->ft);
		slot->ft = NULL;
	}
	if (slot->owner) {
		lv_tiny_ttf_destroy(slot->owner);
		slot->owner = NULL;
	}
	slot->family = family;
	slot->smoothing = (uint8_t)smooth;
	slot->hinting = (uint8_t)hint;
	if (!family)
		return fallback;
	bool strong = role == UI_T_CAPTION_STRONG || role == UI_T_BODY_STRONG ||
	              role == UI_T_TITLE || role == UI_T_HEADLINE || role == UI_T_DISPLAY;
	unsigned px = sizes[role];
	if (family == FW89_FONT_SIEMENS)
		px = px <= 16 ? px : px == 17 ? 20 : px == 22 ? 26 : 64;
	else if (role == UI_T_DISPLAY)
		px = 54;
	const char *name = ui_font_file_name(family, strong);
	if (!name) {
		slot->family = FW89_FONT_DEFAULT;
		return fallback;
	}
	size_t len = 0;
	const uint8_t *data = font_load(name, &len);
	if (!data) {
		slot->family = FW89_FONT_DEFAULT;
		return fallback;
	}
	struct ui_font_options options = {.hinting = (uint8_t)hint, .smoothing = (uint8_t)smooth};
	if (!ui_font_options_legacy(options))
		slot->ft = ui_ft_create(&slot->view, data, len, px, fallback, options);
	if (slot->ft)
		return &slot->view;
	slot->owner = lv_tiny_ttf_create_data_ex(data, len, (int32_t)px,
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
        {6, FW89_SETTING_INT, "hinting", 0, FW89_FONT_HINT_COUNT - 1,
         FW89_FONT_HINT_OFF, NULL},
};
static const struct fw89_settings_def font_def = {
        .name = "ui-font", .version = 1, .keys = font_keys, .count = 6};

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
	value = fw89_settings_get_int(st, 6);
	if (value >= 0 && value < FW89_FONT_HINT_COUNT)
		font_hinting = (unsigned)value;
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

unsigned el89_legacy_font_selected(void) {
	return font_family;
}

int el89_legacy_font_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	font_family = family;
	int rc = font_store(1, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned el89_legacy_font_title_selected(void) {
	return title_family;
}

int el89_legacy_font_title_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	title_family = family;
	int rc = font_store(3, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned el89_legacy_font_clock_selected(void) {
	return clock_family;
}

int el89_legacy_font_clock_set(unsigned family) {
	if (family >= FW89_FONT_COUNT)
		return -EINVAL;
	clock_family = family;
	int rc = font_store(4, (int32_t)family);
	ui_rebuild_all();
	return rc;
}

unsigned el89_legacy_font_text_size(void) {
	return text_size;
}

int el89_legacy_font_text_size_set(unsigned size) {
	if (size >= FW89_FONT_TEXT_SIZE_COUNT)
		return -EINVAL;
	text_size = size;
	int rc = font_store(2, (int32_t)size);
	ui_rebuild_all();
	return rc;
}

unsigned el89_legacy_font_smoothing_selected(void) {
	return font_smoothing;
}

int el89_legacy_font_smoothing_set(unsigned mode) {
	if (mode >= FW89_FONT_SMOOTH_COUNT)
		return -EINVAL;
	font_smoothing = mode;
	int rc = font_store(5, (int32_t)mode);
	ui_rebuild_all();
	return rc;
}

unsigned el89_legacy_font_hinting_selected(void) {
	return font_hinting;
}

int el89_legacy_font_hinting_set(unsigned level) {
	if (level >= FW89_FONT_HINT_COUNT)
		return -EINVAL;
	font_hinting = level;
	int rc = font_store(6, (int32_t)level);
	ui_rebuild_all();
	return rc;
}

const char *el89_legacy_font_name(unsigned family) {
	static const char *const labels[FW89_FONT_COUNT] = {
	        "settings.font_default",
	        "settings.font_roboto",
	        "settings.font_open_sans",
	        "settings.font_siemens",
	        "settings.font_ubuntu",
	};
	return family < FW89_FONT_COUNT ? ui_tr(labels[family]) : "";
}
