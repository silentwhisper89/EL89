/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>

/* Theme selection (SDK 0.72). A subset of the old 7cmOS theme API: the FW89 scheme and
   13 built-in 7cmOS colour schemes, each with dark and light variants. */
unsigned fw89_theme_scheme_count(void);
const char *fw89_theme_scheme_id(unsigned index);
const char *fw89_theme_scheme_name(unsigned index);
unsigned fw89_theme_selected(bool *light);
/* Apply the scheme variant and remember it for the next start. 0, or a storage error. */
int fw89_theme_apply(unsigned index, bool light);
