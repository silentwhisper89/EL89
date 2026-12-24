/* SPDX-License-Identifier: MIT */
#include "font_render.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include FT_LCD_FILTER_H
#include FT_DRIVER_H
#include FT_MODULE_H

#include <limits.h>
#include <stdlib.h>

#ifndef FT_CONFIG_OPTION_SUBPIXEL_RENDERING
#error "7cmOS requires the Ubuntu FreeType subpixel rendering option"
#endif

struct ui_raster {
	FT_Library library;
	FT_Face face;
	FT_Int32 flags;
	FT_Render_Mode mode;
	bool ubuntu;
};

static bool has_instructions(FT_Face face) {
	const TT_MaxProfile *profile = FT_Get_Sfnt_Table(face, ft_sfnt_maxp);
	if (profile && profile->maxSizeOfInstructions)
		return true;
	FT_ULong size = 0;
	return (FT_Load_Sfnt_Table(face, FT_MAKE_TAG('f', 'p', 'g', 'm'), 0, NULL, &size) == 0 &&
	               size) ||
	       (FT_Load_Sfnt_Table(face, FT_MAKE_TAG('p', 'r', 'e', 'p'), 0, NULL, &size) == 0 && size);
}

struct ui_raster *ui_raster_open(
        const void *data, size_t size, unsigned px, struct ui_font_options o) {
	if (!size || size > LONG_MAX || !ui_font_options_valid(o))
		return NULL;
	struct ui_raster *r = calloc(1, sizeof(*r));
	if (!r)
		return NULL;
	if (FT_Init_FreeType(&r->library))
		goto fail;
	FT_UInt version =
	        o.hinting == UI_HINT_FULL ? TT_INTERPRETER_VERSION_35 : TT_INTERPRETER_VERSION_40;
	if (FT_Property_Set(r->library, "truetype", "interpreter-version", &version) ||
	        FT_New_Memory_Face(r->library, data, (FT_Long)size, 0, &r->face) ||
	        !FT_IS_SCALABLE(r->face) || FT_Set_Pixel_Sizes(r->face, 0, px))
		goto fail;

	bool vertical = o.order == UI_FONT_VRGB || o.order == UI_FONT_VBGR;
	if (o.smoothing == UI_FONT_LCD) {
		static const FT_LcdFilter filters[] = {
		        [UI_FILTER_DEFAULT] = FT_LCD_FILTER_DEFAULT,
		        [UI_FILTER_LIGHT] = FT_LCD_FILTER_LIGHT,
		        [UI_FILTER_OFF] = FT_LCD_FILTER_NONE,
		};
		/* FreeType 2.14 accumulates in bytes. Scale the historical
		 * 16:64:112:64:16 taps by 15/16 so their sum fits, then restore
		 * the gain with saturation when copying the mask. */
		FT_Byte ubuntu[] = {15, 60, 105, 60, 15};
		r->ubuntu = o.filter == UI_FILTER_UBUNTU;
		FT_Error err = r->ubuntu ? FT_Library_SetLcdFilterWeights(r->library, ubuntu)
		                         : FT_Library_SetLcdFilter(r->library, filters[o.filter]);
		if (err)
			goto fail;
		r->mode = vertical ? FT_RENDER_MODE_LCD_V : FT_RENDER_MODE_LCD;
	} else {
		r->mode = o.smoothing == UI_FONT_MONO ? FT_RENDER_MODE_MONO : FT_RENDER_MODE_NORMAL;
	}

	r->flags = FT_LOAD_NO_BITMAP;
	if (o.hinting == UI_HINT_OFF)
		r->flags |= FT_LOAD_NO_HINTING;
	else if (o.hinting == UI_HINT_LIGHT)
		r->flags |= FT_LOAD_FORCE_AUTOHINT | FT_LOAD_TARGET_LIGHT;
	else if (!has_instructions(r->face))
		r->flags |= FT_LOAD_FORCE_AUTOHINT | FT_LOAD_TARGET_NORMAL;
	else if (o.hinting == UI_HINT_FULL)
		r->flags |= FT_LOAD_NO_AUTOHINT | FT_LOAD_TARGET_(r->mode);
	else
		r->flags |= FT_LOAD_TARGET_NORMAL;
	return r;

fail:
	ui_raster_close(r);
	return NULL;
}

void ui_raster_close(struct ui_raster *r) {
	if (!r)
		return;
	if (r->face)
		FT_Done_Face(r->face);
	if (r->library)
		FT_Done_FreeType(r->library);
	free(r);
}

unsigned ui_raster_index(struct ui_raster *r, uint32_t cp) {
	return FT_Get_Char_Index(r->face, cp);
}

int ui_raster_kern(struct ui_raster *r, unsigned index, uint32_t next) {
	FT_Vector vector;
	unsigned right = ui_raster_index(r, next);
	if (!right || FT_Get_Kerning(r->face, index, right, FT_KERNING_DEFAULT, &vector))
		return 0;
	return (int)(vector.x / 64);
}

static uint8_t lcd_coverage(const struct ui_raster *r, uint8_t value) {
	if (!r->ubuntu)
		return value;
	unsigned scaled = (value * 16u + 7) / 15;
	return scaled > 255 ? 255 : scaled;
}

static const uint8_t *row(const FT_Bitmap *b, unsigned y) {
	return b->pitch >= 0 ? b->buffer + y * (size_t)b->pitch
	                     : b->buffer + (b->rows - 1 - y) * (size_t)(-(int64_t)b->pitch);
}

struct ui_glyph *ui_raster_glyph(struct ui_raster *r, unsigned index) {
	if (!index || FT_Load_Glyph(r->face, index, r->flags))
		return NULL;

	FT_GlyphSlot slot = r->face->glyph;
	const FT_Pos advance = slot->advance.x;
	if (advance < 0 || advance > UINT16_MAX * 64L - 32)
		return NULL;
	if (slot->format == FT_GLYPH_FORMAT_OUTLINE && !slot->outline.n_points) {
		struct ui_glyph *blank = calloc(1, sizeof(*blank));
		if (blank) {
			blank->advance = (advance + 32) / 64;
			blank->channels =
			        r->mode == FT_RENDER_MODE_LCD || r->mode == FT_RENDER_MODE_LCD_V ? 3 : 1;
		}
		return blank;
	}
	if (FT_Render_Glyph(slot, r->mode))
		return NULL;
	const FT_Bitmap *b = &slot->bitmap;
	unsigned w = b->width, h = b->rows;
	unsigned channels = 1;
	if (b->pixel_mode == FT_PIXEL_MODE_LCD) {
		if (w % 3)
			return NULL;
		w /= 3;
		channels = 3;
	} else if (b->pixel_mode == FT_PIXEL_MODE_LCD_V) {
		if (h % 3)
			return NULL;
		h /= 3;
		channels = 3;
	} else if (b->pixel_mode != FT_PIXEL_MODE_MONO && b->pixel_mode != FT_PIXEL_MODE_GRAY) {
		return NULL;
	}
	const int64_t y_offset = (int64_t)slot->bitmap_top - h;
	if (w > 256 || h > 256 || slot->bitmap_left < INT16_MIN || slot->bitmap_left > INT16_MAX ||
	        y_offset < INT16_MIN || y_offset > INT16_MAX)
		return NULL;

	struct ui_glyph *g = malloc(sizeof(*g) + w * h * channels);
	if (!g)
		return NULL;
	*g = (struct ui_glyph){w, h, (advance + 32) / 64, slot->bitmap_left, y_offset, channels};
	for (unsigned y = 0; y < h; ++y) {
		for (unsigned x = 0; x < w; ++x) {
			uint8_t *p = g->pixels + (y * w + x) * channels;
			switch (b->pixel_mode) {
				case FT_PIXEL_MODE_LCD:
					for (unsigned c = 0; c < 3; ++c)
						p[c] = lcd_coverage(r, row(b, y)[3 * x + c]);
					break;
				case FT_PIXEL_MODE_LCD_V:
					for (unsigned c = 0; c < 3; ++c)
						p[c] = lcd_coverage(r, row(b, 3 * y + c)[x]);
					break;
				case FT_PIXEL_MODE_MONO:
					*p = row(b, y)[x / 8] & (0x80 >> (x % 8)) ? 255 : 0;
					break;
				default:
					*p = row(b, y)[x];
					break;
			}
		}
	}
	return g;
}
