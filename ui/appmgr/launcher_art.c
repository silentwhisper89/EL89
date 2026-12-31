/* SPDX-License-Identifier: MIT */
/* The 7cmOS launcher's tile pictures, on the FW89 0.104 .7cicons system. The app pack is the
   global application icon pack (the S40v3/Classic chain by default), and FW89's own glyph is the
   fallback when a pack has no picture. */
#include "launcher_art.h"
#include "ui/core.h"
#include <string.h>

static const char *art_key(const struct launcher_node *node) {
	if (node->kind == LAUNCH_APP && node->target && !strcmp(node->target, "apps"))
		return "menu.installed";
	if (node->kind == LAUNCH_FOLDER || node->kind == LAUNCH_COLLECTION) {
		switch (node->folder) {
		case LAUNCH_ORGANIZER: return "menu.organizer";
		case LAUNCH_GAMES: return "menu.games";
		case LAUNCH_EXTRAS: return "menu.extras";
		case LAUNCH_INSTALLED: return "menu.installed";
		case LAUNCH_QUICK: return "menu.quick";
		default: return "menu.folder";
		}
	}
	return node->target;
}

void ui_launcher_draw_icon(lv_obj_t *box, const struct launcher_node *node, enum launcher_view mode,
        uint16_t fallback_icon, const char *pack, unsigned size, bool selected, bool available,
        bool animate, unsigned speed) {
	(void)pack;
	(void)size;
	(void)speed;
	bool hero = mode == LAUNCH_HERO;
	bool grid = mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN || mode == LAUNCH_LEGACY_GRID ||
	            hero;
	unsigned max = grid ? (UI_DENSITY_COMPACT ? 24 : 40) : (UI_DENSITY_COMPACT ? 14 : 20);
	enum ui_color color = available ? (selected ? UI_C_MENU_SELECTION_ICON : UI_C_MENU_ICON)
	                               : UI_C_TEXT_DISABLED;
	const char *key = art_key(node);
	lv_obj_t *art = key ? ui_app_icon(box, key, max, color) : NULL;
	if (art) {
		lv_obj_align(art, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
		if (available && selected && animate)
			ui_app_icon_play(art, key);
		return;
	}
	lv_obj_t *icon = ui_icon(box, fallback_icon,
	        hero ? UI_IS_HERO : grid ? UI_IS_MENU : UI_IS_LIST, color);
	lv_obj_align(icon, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
}
