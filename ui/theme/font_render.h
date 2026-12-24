/* SPDX-License-Identifier: MIT */
#pragma once

#include "font_mask.h"
#include <stdbool.h>
#include <stddef.h>

enum ui_font_hinting {
	UI_HINT_OFF,
	UI_HINT_LIGHT,
	UI_HINT_NORMAL,
	UI_HINT_FULL,
	UI_HINT_COUNT
};
enum ui_font_smoothing {
	UI_FONT_GRAY,
	UI_FONT_MONO,
	UI_FONT_LCD,
	UI_FONT_SMOOTH_COUNT
};
enum ui_font_order {
	UI_FONT_RGB,
	UI_FONT_BGR,
	UI_FONT_VRGB,
	UI_FONT_VBGR,
	UI_FONT_ORDER_COUNT
};
enum ui_font_filter {
	UI_FILTER_DEFAULT,
	UI_FILTER_UBUNTU,
	UI_FILTER_LIGHT,
	UI_FILTER_OFF,
	UI_FILTER_COUNT
};

struct ui_font_options {
	uint8_t hinting, smoothing, order, filter, order_chosen;
};

static inline bool ui_font_options_valid(struct ui_font_options o) {
	return o.hinting < UI_HINT_COUNT && o.smoothing < UI_FONT_SMOOTH_COUNT &&
	       o.order < UI_FONT_ORDER_COUNT && o.filter < UI_FILTER_COUNT && o.order_chosen <= 1;
}

static inline bool ui_font_options_legacy(struct ui_font_options o) {
	return o.hinting == UI_HINT_OFF && o.smoothing == UI_FONT_GRAY;
}

static inline bool ui_font_options_equal(struct ui_font_options a, struct ui_font_options b) {
	return a.hinting == b.hinting && a.smoothing == b.smoothing &&
	       (a.smoothing != UI_FONT_LCD || (a.order == b.order && a.filter == b.filter));
}

struct ui_raster;
struct ui_glyph {
	uint16_t w, h, advance;
	int16_t x, y;
	uint8_t channels;
	uint8_t pixels[];
};

struct ui_raster *ui_raster_open(
        const void *data, size_t size, unsigned px, struct ui_font_options options);
void ui_raster_close(struct ui_raster *raster);
unsigned ui_raster_index(struct ui_raster *raster, uint32_t cp);
int ui_raster_kern(struct ui_raster *raster, unsigned index, uint32_t next);
struct ui_glyph *ui_raster_glyph(struct ui_raster *raster, unsigned index);
