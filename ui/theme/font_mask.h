/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

#define UI_LCD_GLYPH_FORMAT 0x7e

struct ui_lcd_mask {
	const uint8_t *pixels;
	uint16_t stride;
	uint8_t reversed;
};

static inline unsigned ui_mask_mix(unsigned bg, unsigned fg, unsigned coverage, unsigned opacity) {
	unsigned alpha = (coverage * opacity + 127) / 255;
	return (bg * (255 - alpha) + fg * alpha + 127) / 255;
}

static inline uint16_t ui_lcd_blend565(uint16_t bg, uint8_t r8, uint8_t g8, uint8_t b8,
        const uint8_t *coverage, unsigned reversed, unsigned opacity) {
	unsigned r = bg >> 11;
	unsigned g = (bg >> 5) & 63;
	unsigned b = bg & 31;
	unsigned first = reversed ? 2 : 0;
	r = (ui_mask_mix((r << 3) | (r >> 2), r8, coverage[first], opacity) * 31 + 127) / 255;
	g = (ui_mask_mix((g << 2) | (g >> 4), g8, coverage[1], opacity) * 63 + 127) / 255;
	b = (ui_mask_mix((b << 3) | (b >> 2), b8, coverage[2 - first], opacity) * 31 + 127) / 255;
	return (r << 11) | (g << 5) | b;
}
