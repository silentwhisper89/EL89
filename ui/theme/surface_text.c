/* SPDX-License-Identifier: MIT */
/*
 * Text on SDK drawing surfaces: the tgram ELF screen draws with its own text calls, and the
 * FW89 Telegram port needs the same fonts as the rest of the interface without linking LVGL
 * into the app.  Text is measured and rasterised glyph by glyph from the theme's lv_font_t.
 */
#include <fw89/canvas.h>
#include <fw89/ui.h>

#include <lvgl.h>
#include <string.h>

#include "ui/core.h"

static const lv_font_t *surface_font(int style) {
	switch (style) {
		case FW89_TEXT_CAPTION: return ui_font(UI_T_CAPTION);
		case FW89_TEXT_CAPTION_STRONG: return ui_font(UI_T_CAPTION_STRONG);
		case FW89_TEXT_BODY: return ui_font(UI_T_BODY);
		case FW89_TEXT_BODY_STRONG: return ui_font(UI_T_BODY_STRONG);
		case FW89_TEXT_TITLE: return ui_font(UI_T_TITLE);
		case FW89_TEXT_HEADLINE: return ui_font(UI_T_HEADLINE);
		case FW89_TEXT_CLOCK: return ui_font(UI_T_DISPLAY);
		case FW89_TEXT_MONO: return ui_font(UI_T_MONO);
		default: return ui_font(UI_T_BODY);
	}
}

/* UTF-8 decoder used only for the font's own text runs. */
static uint32_t utf8_next(const char **pp) {
	const unsigned char *p = (const unsigned char *)*pp;
	uint32_t c = *p++;
	unsigned more;

	if (c < 0x80) {
		*pp = (const char *)p;
		return c;
	}
	more = c >= 0xF0 ? 3u : c >= 0xE0 ? 2u : 1u;
	if ((c & (0x3F >> more)) == 0 && more > 1) {
		*pp = (const char *)p;
		return 0;
	}
	c &= 0x3F >> more;
	while (more--) {
		if ((*p & 0xC0) != 0x80) {
			*pp = (const char *)p;
			return '?';
		}
		c = (c << 6) | (*p++ & 0x3F);
	}
	*pp = (const char *)p;
	return c;
}

static bool mask_format(lv_font_glyph_format_t format) {
	return format == LV_FONT_GLYPH_FORMAT_A1 || format == LV_FONT_GLYPH_FORMAT_A2 ||
	       format == LV_FONT_GLYPH_FORMAT_A3 || format == LV_FONT_GLYPH_FORMAT_A4 ||
	       format == LV_FONT_GLYPH_FORMAT_A8;
}


int fw89_text_height(int style) {
	const lv_font_t *font = surface_font(style);
	return font ? font->line_height : 0;
}

static void blend_mask(struct fw89_surface *surf, int x, int y, const uint8_t *mask,
		int w, int h, int stride, uint16_t color) {
	unsigned r = ((color >> 11) & 0x1F) * 255u / 31u;
	unsigned g = ((color >> 5) & 0x3F) * 255u / 63u;
	unsigned b = (color & 0x1F) * 255u / 31u;

	for (int row = 0; row < h; row++) {
		int yy = y + row;
		if (yy < 0 || yy >= surf->h)
			continue;
		const uint8_t *m = mask + (size_t)row * (size_t)stride;
		uint16_t *d = surf->px + (size_t)yy * (size_t)surf->stride;
		for (int col = 0; col < w; col++) {
			int xx = x + col;
			unsigned a = m[col];

			if (!a || xx < 0 || xx >= surf->w)
				continue;
			if (a >= 255) {
				d[xx] = color;
			} else {
				uint16_t old = d[xx];
				unsigned orr = ((old >> 11) & 0x1F) * 255u / 31u;
				unsigned og = ((old >> 5) & 0x3F) * 255u / 63u;
				unsigned ob = (old & 0x1F) * 255u / 31u;
				unsigned inv = 255u - a;

				orr = (r * a + orr * inv + 127u) / 255u;
				og = (g * a + og * inv + 127u) / 255u;
				ob = (b * a + ob * inv + 127u) / 255u;
				d[xx] = fw89_rgb((uint8_t)orr, (uint8_t)og, (uint8_t)ob);
			}
		}
	}
}

void fw89_surface_text(struct fw89_surface *surf, int x, int y,
		int style, uint16_t color, const char *utf8) {
	static lv_draw_buf_t glyph_buf;
	static uint8_t glyph_data[64 * 64] __attribute__((aligned(4)));
	static bool ready;
	const lv_font_t *font = surface_font(style);
	const char *p = utf8;
	int pen = x;

	if (!surf || !utf8 || !surf->px || !font)
		return;
	if (!ready) {
		if (lv_draw_buf_init(&glyph_buf, 64, 64, LV_COLOR_FORMAT_A8, 64,
		        glyph_data, sizeof(glyph_data)) != LV_RESULT_OK)
			return;
		ready = true;
	}
	while (*p) {
		uint32_t cp = utf8_next(&p);
		lv_font_glyph_dsc_t g;

		if (!cp)
			continue;
		memset(&g, 0, sizeof(g));
		if (!lv_font_get_glyph_dsc(font, &g, cp, 0))
			continue;
		if (g.box_w && g.box_h && mask_format(g.format)) {
			lv_draw_buf_t *dst = lv_draw_buf_reshape(&glyph_buf, LV_COLOR_FORMAT_A8,
			                                       g.box_w, g.box_h, LV_STRIDE_AUTO);
			if (dst) {
				const void *bm = lv_font_get_glyph_bitmap(&g, dst);
				if (bm) {
					const lv_draw_buf_t *out = (const lv_draw_buf_t *)bm;
					int gy = y + (font->line_height - font->base_line) -
					         g.box_h - g.ofs_y;
					blend_mask(surf, pen + g.ofs_x, gy, out->data,
					           g.box_w, g.box_h, out->header.stride, color);
				}
			}
		}
		pen += g.adv_w;
		lv_font_glyph_release_draw_data(&g);
	}
}
