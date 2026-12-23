/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>

/* Theme selection (SDK 0.72). A small subset of the old 7cmOS theme API, currently with
   one built-in colour scheme and its dark/light variants. */
unsigned fw89_theme_scheme_count(void);
const char *fw89_theme_scheme_id(unsigned index);
const char *fw89_theme_scheme_name(unsigned index);
unsigned fw89_theme_selected(bool *light);
/* Apply the scheme variant and remember it for the next start. 0, or a storage error. */
int fw89_theme_apply(unsigned index, bool light);
