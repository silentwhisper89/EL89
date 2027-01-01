/* SPDX-License-Identifier: MIT */
/*
 * The EL89 0.87 UI font families and the per-role typography settings. These are the old
 * .el89font/FreeType engine, kept under the el89_legacy_ prefix because the current FW89 SDK
 * has its own TrueType slot API (fw89/system/fonts.h). System API.
 */
#pragma once

#include <stdbool.h>

enum fw89_font_family {
	FW89_FONT_DEFAULT = 0,
	FW89_FONT_ROBOTO,
	FW89_FONT_OPEN_SANS,
	FW89_FONT_SIEMENS,
	FW89_FONT_UBUNTU,
	FW89_FONT_COUNT
};

enum fw89_font_text_size {
	FW89_FONT_TEXT_SMALL,
	FW89_FONT_TEXT_NORMAL,
	FW89_FONT_TEXT_LARGE,
	FW89_FONT_TEXT_SIZE_COUNT,
};

enum fw89_font_hinting {
	FW89_FONT_HINT_OFF,
	FW89_FONT_HINT_LIGHT,
	FW89_FONT_HINT_NORMAL,
	FW89_FONT_HINT_FULL,
	FW89_FONT_HINT_COUNT,
};

enum fw89_font_smoothing {
	FW89_FONT_SMOOTH_GRAY,
	FW89_FONT_SMOOTH_MONO,
	FW89_FONT_SMOOTH_COUNT,
};

unsigned el89_legacy_font_selected(void);
int el89_legacy_font_set(unsigned family);
const char *el89_legacy_font_name(unsigned family);
unsigned el89_legacy_font_title_selected(void);
int el89_legacy_font_title_set(unsigned family);
unsigned el89_legacy_font_clock_selected(void);
int el89_legacy_font_clock_set(unsigned family);
unsigned el89_legacy_font_text_size(void);
int el89_legacy_font_text_size_set(unsigned size);
unsigned el89_legacy_font_smoothing_selected(void);
int el89_legacy_font_smoothing_set(unsigned mode);
unsigned el89_legacy_font_hinting_selected(void);
int el89_legacy_font_hinting_set(unsigned level);
int el89_legacy_font_pack_install(const char *path);
/* Installs the pack's TTF files to phone memory (/data/Fonts) or the card (/card/Fonts); the
   same files on the other storage are removed. */
int el89_legacy_font_pack_install_to(const char *path, bool card);
/* The old Typography page also had the Animations toggle. */
bool fw89_animations_enabled(void);
int fw89_animations_set(bool on);
bool el89_legacy_font_available(unsigned family);
