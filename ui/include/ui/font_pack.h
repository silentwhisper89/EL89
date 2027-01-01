/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>

/* The external UI font families (.el89font, installed under /data/Fonts or /card/Fonts). */
const char *ui_font_file_name(unsigned family, bool strong);
bool ui_font_family_available(unsigned family);
int ui_font_pack_install_to(const char *path, bool card);
int ui_font_pack_install(const char *path);
