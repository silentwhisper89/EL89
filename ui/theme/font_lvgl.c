/* SPDX-License-Identifier: MIT */
#include "font_lvgl.h"
#include <stdlib.h>
#include <string.h>

enum {
	CACHE_SLOTS = 48,
	CACHE_BYTES = 32 * 1024
};
struct cached_glyph {
	unsigned index;
	struct ui_glyph *glyph;
};
struct ui_ft_face {
	struct ui_raster *raster;
	struct cached_glyph cache[CACHE_SLOTS];
	size_t bytes;
	struct ui_lcd_mask lcd;
};

static size_t glyph_bytes(const struct ui_glyph *glyph) {
	return sizeof(*glyph) + (size_t)glyph->w * glyph->h * glyph->channels;
}

static void evict(struct ui_ft_face *face, struct cached_glyph *entry) {
	if (entry->glyph) {
		face->bytes -= glyph_bytes(entry->glyph);
		free(entry->glyph);
		*entry = (struct cached_glyph){0};
	}
}

static struct ui_glyph *cached(struct ui_ft_face *face, unsigned index) {
	struct cached_glyph *entry = &face->cache[index % CACHE_SLOTS];
	if (entry->glyph && entry->index == index)
		return entry->glyph;
	struct ui_glyph *glyph = ui_raster_glyph(face->raster, index);
	if (!glyph)
		return NULL;
	size_t bytes = glyph_bytes(glyph);
	if (bytes > CACHE_BYTES) {
		free(glyph);
		return NULL;
	}
	evict(face, entry);
	for (unsigned i = 0; face->bytes + bytes > CACHE_BYTES; ++i)
		evict(face, &face->cache[i]);
	*entry = (struct cached_glyph){index, glyph};
	face->bytes += bytes;
	return glyph;
}

static bool describe(const lv_font_t *font, lv_font_glyph_dsc_t *d, uint32_t cp, uint32_t next) {
	struct ui_ft_face *face = (void *)font->dsc;
	unsigned index = ui_raster_index(face->raster, cp);
	const struct ui_glyph *glyph = index ? cached(face, index) : NULL;
	if (!glyph)
		return false;
	int advance = glyph->advance + ui_raster_kern(face->raster, index, next);
	*d = (lv_font_glyph_dsc_t){.adv_w = advance > 0 ? advance : 0,
	        .box_w = glyph->w,
	        .box_h = glyph->h,
	        .ofs_x = glyph->x,
	        .ofs_y = glyph->y,
	        .gid.index = index,
	        .format = glyph->channels == 3 ? (lv_font_glyph_format_t)UI_LCD_GLYPH_FORMAT
			                               : LV_FONT_GLYPH_FORMAT_A8};
	return true;
}

static const void *bitmap(lv_font_glyph_dsc_t *d, lv_draw_buf_t *buf) {
	struct ui_ft_face *face = (void *)d->resolved_font->dsc;
	const struct ui_glyph *glyph = cached(face, d->gid.index);
	if (!glyph)
		return NULL;
	if (glyph->channels == 3) {
		face->lcd.pixels = glyph->pixels;
		face->lcd.stride = 3 * glyph->w;
		return &face->lcd;
	}
	if (!buf || buf->header.stride < glyph->w || buf->header.h < glyph->h)
		return NULL;
	for (unsigned y = 0; y < glyph->h; ++y)
		memcpy(buf->data + y * buf->header.stride, glyph->pixels + y * glyph->w, glyph->w);
	return buf;
}

struct ui_ft_face *ui_ft_create(lv_font_t *view, const void *data, size_t size, unsigned px,
        const lv_font_t *fallback, struct ui_font_options options) {
	struct ui_ft_face *face = calloc(1, sizeof(*face));
	if (!face)
		return NULL;
	face->raster = ui_raster_open(data, size, px, options);
	if (!face->raster) {
		free(face);
		return NULL;
	}
	face->lcd.reversed = options.order == UI_FONT_BGR || options.order == UI_FONT_VBGR;
	*view = (lv_font_t){.get_glyph_dsc = describe,
	        .get_glyph_bitmap = bitmap,
	        .line_height = fallback->line_height,
	        .base_line = fallback->base_line,
	        .fallback = fallback,
	        .dsc = face,
	        .kerning = LV_FONT_KERNING_NORMAL};
	return face;
}

void ui_ft_destroy(struct ui_ft_face *face) {
	if (!face)
		return;
	for (unsigned i = 0; i < CACHE_SLOTS; ++i)
		evict(face, &face->cache[i]);
	ui_raster_close(face->raster);
	free(face);
}
