/* SPDX-License-Identifier: MIT */
/* The 7cmOS launcher's tile artwork: the old Classic app bitmaps when the selected pack has
   them, otherwise the current font glyphs. The icon animations of the old branch are not
   ported yet. */
#include "launcher_art.h"
#include "launcher_compat.h"

static const char *art_key(const struct launcher_node *node) {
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
	(void)size;
	(void)animate;
	(void)speed;
	bool hero = mode == LAUNCH_HERO;
	bool grid = mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN ||
	            mode == LAUNCH_LEGACY_GRID || hero;
	bool compact = !grid;
	const char *key = art_key(node);
	const lv_image_dsc_t *art = key && available
	        ? ui_icon_pack_image_for(pack, key, compact)
	        : NULL;
	if (art) {
		lv_obj_t *image = lv_image_create(box);
		lv_image_set_src(image, art);
		lv_obj_align(image, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
		return;
	}
	lv_obj_t *icon = ui_icon(box, fallback_icon, hero ? UI_IS_HERO : grid ? UI_IS_MENU : UI_IS_LIST,
	        available ? (selected ? UI_C_MENU_SELECTION_FOREGROUND : UI_C_ACCENT) : UI_C_TEXT3);
	lv_obj_align(icon, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
}
