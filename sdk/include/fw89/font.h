/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>

/* 7cmOS UI font families (SDK 0.74). The built-in bitmap fonts remain the fallback. */
enum fw89_font_family {
	FW89_FONT_DEFAULT = 0,
	FW89_FONT_ROBOTO,
	FW89_FONT_OPEN_SANS,
	FW89_FONT_SIEMENS,
	FW89_FONT_UBUNTU,
	FW89_FONT_COUNT
};

/* Text size of the body roles (SDK 0.84). */
enum fw89_font_text_size {
	FW89_FONT_TEXT_SMALL,
	FW89_FONT_TEXT_NORMAL,
	FW89_FONT_TEXT_LARGE,
	FW89_FONT_TEXT_SIZE_COUNT,
};

/* TrueType hinting (SDK 0.84). */
enum fw89_font_hinting {
	FW89_FONT_HINT_OFF,
	FW89_FONT_HINT_LIGHT,
	FW89_FONT_HINT_NORMAL,
	FW89_FONT_HINT_FULL,
	FW89_FONT_HINT_COUNT,
};

/* Glyph smoothing (SDK 0.84). EL71 supports grayscale and monochrome. */
enum fw89_font_smoothing {
	FW89_FONT_SMOOTH_GRAY,
	FW89_FONT_SMOOTH_MONO,
	FW89_FONT_SMOOTH_COUNT,
};

unsigned fw89_font_selected(void);
/* Select a family, remember it and rebuild the interface. */
int fw89_font_set(unsigned family);
const char *fw89_font_name(unsigned family);
/* Per-group families: 0 inherits the main family, else fw89_font_family. */
unsigned fw89_font_title_selected(void);
int fw89_font_title_set(unsigned family);
unsigned fw89_font_clock_selected(void);
int fw89_font_clock_set(unsigned family);
unsigned fw89_font_text_size(void);
int fw89_font_text_size_set(unsigned size);
unsigned fw89_font_smoothing_selected(void);
int fw89_font_smoothing_set(unsigned mode);
unsigned fw89_font_hinting_selected(void);
int fw89_font_hinting_set(unsigned level);
/* Install a .el89font pack into /data/Fonts. */
int fw89_font_pack_install(const char *path);
/* Whether the family's regular and bold files are installed. */
bool fw89_font_available(unsigned family);
