/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>

/* Theme selection (SDK 0.72). A subset of the old 7cmOS theme API: the FW89 scheme, 13
   built-in 7cmOS schemes and user .7cscheme files from the card or Shared/Downloads. */
unsigned fw89_theme_scheme_count(void);
const char *fw89_theme_scheme_id(unsigned index);
const char *fw89_theme_scheme_name(unsigned index);
unsigned fw89_theme_selected(bool *light);
/* Apply the scheme variant and remember it for the next start. 0, or a storage error. */
int fw89_theme_apply(unsigned index, bool light);
/* Import a validated .7cscheme file into the phone's theme list. (SDK 0.78) */
int fw89_theme_import(const char *path);

/* Install a .el89theme pack from the card. */
int fw89_theme_pack_install(const char *path);
/* Install to the phone, or to the memory card when CARD is true and it is mounted. (SDK 0.85) */
int fw89_theme_pack_install_to(const char *path, bool card);
/* User themes (imported .7cscheme files and installed theme packs), in display order. (SDK 0.85) */
unsigned fw89_theme_user_count(void);
/* Delete user theme INDEX: its pack directory or its .7cscheme file. (SDK 0.85) */
int fw89_theme_user_delete(unsigned index);

/* Global UI animations (SDK 0.84): boot, charging, marquee, cursor. */
bool fw89_animations_enabled(void);
int fw89_animations_set(bool on);
