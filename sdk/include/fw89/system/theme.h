/* SPDX-License-Identifier: MIT */
/*
 * The .7cscheme manager used by the built-in Settings app. User schemes can have any colours,
 * so a trial of a user scheme is shown for a few seconds and kept only when confirmed.
 * Call from the UI thread. Errors are negative errno values.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include <fw89/theme.h>

#define FW89_THEME_DARK  1u
#define FW89_THEME_LIGHT 2u

#define FW89_THEME_ID_MAX   48
#define FW89_THEME_USER_MAX 32 /* installed schemes and theme packs */

struct fw89_theme_info {
	char id[FW89_THEME_ID_MAX];
	char name[100], author[100], version[32], licence[64], description[240];
	char parent[FW89_THEME_ID_MAX]; /* the built-in scheme it inherits; "" for a built-in one */
	unsigned modes;                 /* FW89_THEME_DARK | FW89_THEME_LIGHT */
	unsigned unknown;               /* tokens this firmware doesn't know */
	unsigned low_contrast;          /* pairs of colours that are hard to tell apart */
};

bool fw89_theme_builtin(unsigned index);
unsigned fw89_theme_modes(unsigned index);
/* The index of a scheme, or -ENOENT. */
int fw89_theme_find(const char *id);
int fw89_theme_info(unsigned index, struct fw89_theme_info *info);

/* Reads a .7cscheme file: -EBADMSG or -EINVAL if it isn't a valid one, -EPROTONOSUPPORT for
   another version of the format, -EFBIG over 64 KiB. */
int fw89_theme_file_info(const char *path, struct fw89_theme_info *info);
/*
 * Installs a .7cscheme file. A scheme that is not in use is written at once; a new version of the
 * scheme in use is shown from RAM and its file is written only by fw89_theme_keep(). The scheme
 * is shown as a trial. Returns 0 with fw89_theme_trial_seconds() > 0, or an error.
 */
int fw89_theme_install(const char *path);
/* Copies the file of an installed scheme, as it came, to a folder: "ID.7cscheme", with a number
   when that exists. Its path is in path. */
int fw89_theme_export(unsigned index, const char *folder, char *path, size_t len);
/* Removes an installed scheme; the default one is applied first if it is in use. */
int fw89_theme_delete(unsigned index);
/* The default scheme, dark. */
int fw89_theme_reset(void);

/* Shows a user scheme variant for FW89_THEME_TRIAL_S seconds, then the scheme before it again
   unless fw89_theme_keep() was called: colours can make a phone unreadable. */
#define FW89_THEME_TRIAL_S 15
int fw89_theme_trial(unsigned index, bool light);
int fw89_theme_keep(void);
void fw89_theme_cancel(void);
/* Seconds left of the trial, 0 without one. */
unsigned fw89_theme_trial_seconds(void);
