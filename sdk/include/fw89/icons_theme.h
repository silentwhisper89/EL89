/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Icon packs (SDK 0.76, a subset of the old 7cmOS API). The application group lists the
   compiled S40v3 menu pack, installed .el89icons menu packs and installed .7cicons application
   packs. The system group lists the S40v3 glyph default and installed .7cicons system packs.
   The status group lists the S40v3 signal/battery pack, .el89icons status packs and installed
   .7cicons status packs; with a .7cicons status pack the signal and battery art is S40v3. */
enum fw89_icon_group {
	FW89_APP_ICONS,
	FW89_SYSTEM_ICONS,
	FW89_STATUS_ICONS,
	FW89_ICON_GROUPS
};

#define FW89_STRUCT_V_ICON_THEME 1
struct fw89_icon_theme {
	char id[64], name[96], version[32];
	bool installed, active;
};

struct fw89_screen;

/* The preview strip under an icon pack's list (SDK 0.86). Call from a screen's build after
   fw89_list(); pack returns the pack id of a row, "" for FW89's own icons. */
typedef const char *(*fw89_icon_theme_row_fn)(struct fw89_screen *screen, unsigned row);
void fw89_icon_theme_preview(struct fw89_screen *screen, enum fw89_icon_group group,
        fw89_icon_theme_row_fn pack);

unsigned fw89_icon_theme_count(enum fw89_icon_group group);
bool fw89_icon_theme_at(enum fw89_icon_group group, unsigned row, struct fw89_icon_theme *out);
int fw89_icon_theme_select(enum fw89_icon_group group, const char *id);
int fw89_icon_theme_remove(enum fw89_icon_group group, const char *id);
int fw89_icon_theme_install(enum fw89_icon_group group, const char *path); /* SDK 0.82 */

/* Details of an icon pack (SDK 0.86), for the pack information/options screens. */
#define FW89_STRUCT_V_ICON_THEME_INFO 1
struct fw89_icon_theme_info {
	char id[64], name[96], version[32], author[96], licence[64], fallback[64];
	enum fw89_icon_group group;
	unsigned images, animations;
};
/* Reads a .7cicons file's description; negative errno on a bad or unsupported file. */
int fw89_icon_theme_file_info(const char *path, struct fw89_icon_theme_info *out);
/* The details of an installed or built-in pack, by group and id. */
int fw89_icon_theme_info(enum fw89_icon_group group, const char *id,
        struct fw89_icon_theme_info *out);
/* Copies a pack file into folder without replacing an existing file; path gets the destination. */
int fw89_icon_theme_export(enum fw89_icon_group group, const char *id, const char *folder,
        char *path, size_t len);
/* Whether the pack is one of the image's own and can't be replaced or deleted by a file. */
bool fw89_icon_theme_builtin(enum fw89_icon_group group, const char *id);
