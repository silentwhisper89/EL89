/* SPDX-License-Identifier: MIT */
#pragma once

/* 7cmOS UI font families (SDK 0.74). The built-in bitmap fonts remain the fallback. */
enum fw89_font_family {
	FW89_FONT_DEFAULT = 0,
	FW89_FONT_ROBOTO,
	FW89_FONT_OPEN_SANS,
	FW89_FONT_SIEMENS,
	FW89_FONT_UBUNTU,
	FW89_FONT_COUNT
};

unsigned fw89_font_selected(void);
/* Select a family, remember it and rebuild the interface. */
int fw89_font_set(unsigned family);
const char *fw89_font_name(unsigned family);
