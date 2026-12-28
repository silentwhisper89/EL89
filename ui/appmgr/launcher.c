/* SPDX-License-Identifier: MIT */
#include "launcher.h"
#include "launcher_art.h"
#include "launcher_store.h"
#include "ui/icon_packages.h"

#include <fw89/audio.h>
#include <fw89/launcher.h>
#include <fw89/media.h>
#include <fw89/settings.h>
#include <fw89/sms.h>
#include <fw89/stream.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
	PREF_VIEW = 1, PREF_CYCLE, PREF_ANIMATE, PREF_DIGITS, PREF_BADGES,
	PREF_RUNNING, PREF_REMEMBER, PREF_INITIAL, PREF_ART, PREF_FOLDER,
	PREF_SIZE, PREF_SPEED, PREF_CUSTOM, PREF_LAST, PREF_MENU_PACK, PREF_COUNT
};
static const struct fw89_setting keys[] = {
        {PREF_VIEW, FW89_SETTING_INT, "view", 0, LAUNCH_VIEW_COUNT - 1, LAUNCH_CLASSIC, NULL},
        {PREF_CYCLE, FW89_SETTING_BOOL, "cycle", 0, 1, 0, NULL},
        {PREF_ANIMATE, FW89_SETTING_BOOL, "animate", 0, 1, 1, NULL},
        {PREF_DIGITS, FW89_SETTING_BOOL, "digits", 0, 1, 1, NULL},
        {PREF_BADGES, FW89_SETTING_BOOL, "badges", 0, 1, 1, NULL},
        {PREF_RUNNING, FW89_SETTING_BOOL, "running", 0, 1, 1, NULL},
        {PREF_REMEMBER, FW89_SETTING_BOOL, "remember", 0, 1, 1, NULL},
        {PREF_INITIAL, FW89_SETTING_INT, "initial", 0, LAUNCH_SLOTS - 1, 2, NULL},
        {PREF_ART, FW89_SETTING_BOOL, "classic_art", 0, 1, 1, NULL},
        {PREF_FOLDER, FW89_SETTING_INT, "folder_view", 0, 2, 0, NULL},
        {PREF_SIZE, FW89_SETTING_INT, "size", 0, 2, 1, NULL},
        {PREF_SPEED, FW89_SETTING_INT, "speed", 0, 2, 1, NULL},
        {PREF_CUSTOM, FW89_SETTING_BOOL, "custom", 0, 1, 0, NULL},
        {PREF_LAST, FW89_SETTING_INT, "last", 0, 65535, 2, NULL},
        {PREF_MENU_PACK, FW89_SETTING_STR, "icon_pack", 0, 64, 0, "builtin.s40v3.menu"},
};
static const struct fw89_settings_def prefs_def = {
        .name = "launcher", .version = 1, .keys = keys, .count = PREF_COUNT - 1};
static const char *const views[] = {"launcher.classic", "launcher.symbian", "launcher.hero",
        "launcher.compact", "launcher.legacy_grid", "launcher.legacy_list"};
static fw89_settings *prefs;

struct tile {
	lv_obj_t *box, *badge;
	unsigned mark;
};

static struct {
	unsigned folder, focus, first;
	unsigned root_focus, levels, moving;
	char caption[97];
	struct {
		unsigned folder, focus;
		char caption[97];
	} stack[6];
	size_t fixed, count;
	const struct launcher_node *nodes;
	struct launcher_record *records;
	struct tile tiles[LAUNCH_SLOTS];
	bool stored;
} menu;

static int pref(unsigned id) {
	if (!prefs)
		prefs = fw89_settings_open(&prefs_def);
	if (!prefs)
		return keys[id - 1].def;
	return keys[id - 1].type == FW89_SETTING_BOOL ? fw89_settings_get_bool(prefs, id) :
	                                               fw89_settings_get_int(prefs, id);
}

static bool save_pref(unsigned id, int value) {
	pref(id);
	return prefs && !(keys[id - 1].type == FW89_SETTING_BOOL
	        ? fw89_settings_set_bool(prefs, id, value) : fw89_settings_set_int(prefs, id, value));
}

static void menu_pack_choice(char id[64]) {
	bool legacy = pref(PREF_ART);
	if (!prefs || !fw89_settings_get_str(prefs, PREF_MENU_PACK, id, 64)) {
		strcpy(id, legacy ? "builtin.s40v3.menu" : "inherit");
		return;
	}
	if (strcmp(id, "inherit") && !ui_icon_pack_exists(FW89_APP_ICONS, id))
		strcpy(id, "inherit");
}

static const char *menu_pack(char id[64]) {
	menu_pack_choice(id);
	return !strcmp(id, "inherit") ? ui_icon_selection(FW89_APP_ICONS) : id;
}

static bool motion_enabled(void) {
	return pref(PREF_ANIMATE) && ui_animations_on() && !ui_power.dark;
}

static enum launcher_view view(void) {
	enum launcher_view main = pref(PREF_VIEW);
	if (!menu.folder)
		return main;
	int folder_view = pref(PREF_FOLDER);
	return folder_view == 0 ? LAUNCH_LIST : folder_view == 1 ? LAUNCH_SYMBIAN : main;
}

static bool grid(enum launcher_view mode) {
	return mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN || mode == LAUNCH_LEGACY_GRID;
}

static unsigned slots(enum launcher_view mode) {
	if (mode == LAUNCH_HERO)
		return 1;
	if (mode == LAUNCH_CLASSIC)
		return LAUNCH_SLOTS;
	if (mode == LAUNCH_SYMBIAN)
		return ui_body_height(ui_front()) >= 216 && pref(PREF_SIZE) != 2 ? LAUNCH_SLOTS : 9;
	return mode == LAUNCH_LEGACY_GRID ? 9 : 6;
}

static void viewport(enum launcher_view mode) {
	unsigned visible = slots(mode);
	if (grid(mode) || mode == LAUNCH_HERO) {
		menu.first = menu.focus / visible * visible;
		return;
	}
	if (menu.focus < menu.first)
		menu.first = menu.focus;
	else if (menu.focus >= menu.first + visible)
		menu.first = menu.focus + 1 - visible;
	unsigned last = menu.count > visible ? menu.count - visible : 0;
	if (menu.first > last)
		menu.first = last;
}

static const struct fw89_app_def *package_at(unsigned index) {
	for (unsigned i = 0;; i++) {
		const struct fw89_app_def *app = ui_launcher_registered(i);
		if (!app)
			return NULL;
		if (!strncmp(app->id, "pkg.", 4) && index-- == 0)
			return app;
	}
}

static struct launcher_node node_at(unsigned index) {
	if (index >= menu.count)
		return (struct launcher_node){.art = LAUNCH_NO_ART, .icon = FW89_ICON_NONE};
	if (index < menu.fixed)
		return menu.stored ? launcher_store_node(&menu.records[index]) : menu.nodes[index];
	const struct fw89_app_def *app = package_at(index - menu.fixed);
	return app ? (struct launcher_node){app->id, NULL, app->id, NULL, LAUNCH_APP, 0,
	                                    LAUNCH_NO_ART, FW89_ICON_NONE}
	           : (struct launcher_node){.art = LAUNCH_NO_ART, .icon = FW89_ICON_NONE};
}

static const char *node_title(const struct launcher_node *node) {
	const struct fw89_app_def *app = node->target ? ui_launcher_app(node->target, NULL) : NULL;
	return node->title ? ui_tr(node->title) : app ? ui_tr(app->name) : ui_tr("launcher.unavailable");
}

static uint16_t node_icon(const struct launcher_node *node) {
	if (node->icon != FW89_ICON_NONE)
		return node->icon;
	const struct fw89_app_def *app = node->target ? ui_launcher_app(node->target, NULL) : NULL;
	return app ? app->icon : FW89_ICON_FILE;
}

static void model(void) {
	free(menu.records);
	menu.records = NULL;
	menu.stored = (pref(PREF_CUSTOM) || menu.folder == LAUNCH_QUICK) &&
	        !launcher_store_list(menu.folder, &menu.records, &menu.fixed);
	if (!menu.stored)
		menu.nodes = launcher_factory(menu.folder, &menu.fixed);
	menu.count = menu.fixed;
	if (menu.folder == LAUNCH_INSTALLED)
		for (unsigned i = 0;; i++) {
			const struct fw89_app_def *app = ui_launcher_registered(i);
			if (!app)
				break;
			menu.count += !strncmp(app->id, "pkg.", 4);
		}
	if (menu.focus >= menu.count)
		menu.focus = menu.count ? menu.count - 1 : 0;
}

void ui_launcher_enter(void) {
	menu.folder = LAUNCH_ROOT;
	menu.root_focus = pref(PREF_LAST);
	menu.focus = pref(PREF_REMEMBER) ? menu.root_focus : (unsigned)pref(PREF_INITIAL);
	menu.first = 0;
	menu.levels = 0;
	menu.moving = 0;
	menu.caption[0] = 0;
}

void ui_launcher_enter_quick(void) {
	ui_launcher_enter();
	menu.folder = LAUNCH_QUICK;
	menu.focus = 0;
	snprintf(menu.caption, sizeof(menu.caption), "%s", ui_tr("launcher.quick"));
}

static void title(fw89_screen *s, enum launcher_view mode) {
	struct launcher_node node = node_at(menu.focus);
	bool name = !menu.folder || grid(mode) || mode == LAUNCH_HERO;
	const char *folder_name = *menu.caption ? menu.caption : ui_tr(launcher_folder_title(menu.folder));
	const char *heading = menu.moving ? ui_tr("launcher.moving") : name && menu.count ? node_title(&node) :
	                                                                                  folder_name;
	fw89_title(s, heading);
	if (s->header && !s->building)
		lv_label_set_text(lv_obj_get_child(s->header, 0), heading);
	char pill[24];
	unsigned slot = mode == LAUNCH_HERO ? menu.focus % LAUNCH_SLOTS : menu.focus - menu.first;
	if (menu.count > slots(mode))
		snprintf(pill, sizeof(pill), "%u/%zu", menu.focus + 1, menu.count);
	else
		snprintf(pill, sizeof(pill), "%s", launcher_slot_key(slot));
	fw89_title_pill(s, pref(PREF_DIGITS) && menu.count ? pill : NULL);
}

void ui_launcher_build(fw89_screen *s) {
	model();
	enum launcher_view mode = view();
	viewport(mode);
	title(s, mode);
	fw89_softkeys(s, ui_tr("ui.options"), FW89_ICON_CHECK, ui_tr(menu.moving ? "ui.cancel" : "ui.back"));
	s->body = UI_BODY_CUSTOM;
}

static bool playing(void) {
	enum fw89_stream_phase phase = fw89_stream_status().phase;
	return phase == STREAM_PLAYING || phase == STREAM_BUFFERING || ui_play_now()->state == FW89_PLAY_PLAYING;
}

enum { MARK_UNREAD = 0x10000, MARK_MISSED = 0x20000, MARK_RUNNING = 0x30000 };

static unsigned badge(const struct launcher_node *node) {
	if (!node->target)
		return 0;
	const char *id = node->target;
	if (pref(PREF_BADGES) && pref(PREF_VIEW) != LAUNCH_CLASSIC) {
		if (!strncmp(id, "pkg.", 4)) {
			int n = 0;
			if (n > 0) return MARK_UNREAD | (n > 99 ? 100 : n);
		}
		if (!strcmp(id, "music")) {
			if (playing())
				return FW89_ICON_PLAY;
			if (fw89_stream_status().owner[0] || ui_media_now()->song != FW89_MEDIA_NONE)
				return FW89_ICON_PAUSE;
		}
	}
	bool running = false;
	return pref(PREF_RUNNING) && ui_launcher_app(id, &running) && running ? MARK_RUNNING : 0;
}

static void paint_badge(struct tile *tile, const struct launcher_node *node, enum launcher_view mode) {
	unsigned mark = badge(node);
	if (tile->mark == mark)
		return;
	if (tile->badge)
		lv_obj_delete(tile->badge);
	tile->badge = NULL;
	tile->mark = mark;
	if (!mark)
		return;
	lv_obj_t *tag;
	if (mark >= MARK_RUNNING)
		tag = ui_icon(tile->box, FW89_ICON_CIRCLE | FW89_ICON_FILL, UI_IS_INLINE, UI_C_ACCENT_PRIMARY);
	else if (mark >= MARK_UNREAD) {
		char text[5];
		unsigned n = mark & 255;
		snprintf(text, sizeof(text), n > 99 ? "99+" : "%u", n);
		tag = ui_label(tile->box, UI_T_CAPTION, UI_C_ACCENT_FOREGROUND, text);
		ui_set_bg(tag, UI_C_ACCENT_PRIMARY, LV_OPA_COVER);
		lv_obj_set_style_pad_hor(tag, 3, 0);
		lv_obj_set_style_radius(tag, UI_RADIUS_S, 0);
	} else {
		tag = ui_icon(tile->box, mark | FW89_ICON_FILL, UI_IS_INLINE, UI_C_ACCENT_PRIMARY);
	}
	if (!tag)
		return;
	tile->badge = tag;
	if (!grid(mode) && mode != LAUNCH_HERO)
		lv_obj_align(tag, LV_ALIGN_RIGHT_MID, -22, 0);
	else
		lv_obj_align(tag, LV_ALIGN_TOP_RIGHT, -7, 3);
}

static const char *description(const struct launcher_node *node, char *out, size_t cap) {
	if (!node->target)
		return node->kind == LAUNCH_LINK ? ui_tr("launcher.unavailable") : NULL;
	if (!strcmp(node->target, "music")) {
		struct fw89_stream_state stream = fw89_stream_status();
		if (*stream.title && *stream.owner) {
			snprintf(out, cap, "%.60s%s%.60s", stream.artist, *stream.artist ? " — " : "", stream.title);
			return out;
		}
		uint32_t song_id = ui_media_now()->song;
		struct fw89_song song;
		if (song_id != FW89_MEDIA_NONE && !fw89_media_song(song_id, &song)) {
			snprintf(out, cap, "%.60s%s%.60s", song.artist, *song.artist ? " — " : "", song.title);
			return out;
		}
	}
	return NULL;
}

/* Keep the resting tile and preview aligned with ui_port_cursor's tile style. */
static void tile_background(lv_obj_t *box, bool classic, bool selected) {
	ui_set_bg(box, classic ? UI_C_MENU_SELECTION_BACKGROUND : UI_C_ACCENT_PRIMARY,
	        selected ? LV_OPA_COVER : LV_OPA_TRANSP);
	lv_obj_set_style_radius(box, UI_RADIUS_M, 0);
	if (classic) {
		lv_obj_set_style_border_width(box, selected ? 1 : 0, 0);
		lv_obj_set_style_border_color(box, ui_color(UI_C_MENU_SELECTION_BORDER), 0);
	}
}

static void paint_tile(
        struct tile *tile, unsigned index, unsigned slot, enum launcher_view mode, bool selected) {
	struct launcher_node node = node_at(index);
	lv_obj_t *box = tile->box;
	lv_obj_clean(box);
	tile->badge = NULL;
	tile->mark = 0;
	bool hero = mode == LAUNCH_HERO;
	bool is_grid = grid(mode);
	bool classic = mode == LAUNCH_CLASSIC;
	bool available = !node.target || ui_launcher_app(node.target, NULL);
	if (node.kind == LAUNCH_LINK && !node.target)
		available = false;
	tile_background(box, classic, selected && !hero);
	char pack[64];
	ui_launcher_draw_icon(box, &node, mode, node_icon(&node), menu_pack(pack), pref(PREF_SIZE),
	        selected, available, motion_enabled(), pref(PREF_SPEED));
	if (!classic) {
		int color = !available ? UI_C_TEXT_DISABLED : selected && !hero ? UI_C_MENU_SELECTION_FOREGROUND : UI_C_MENU_LABEL;
		lv_obj_t *label = ui_label(box, hero ? UI_T_TITLE : is_grid ? UI_T_CAPTION : UI_T_BODY, color,
		        node_title(&node));
		lv_obj_set_width(label, is_grid || hero ? lv_obj_get_width(box) - 6 : UI_SCREEN_W - 86);
		lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
		if (is_grid || hero) {
			lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
			lv_obj_align(label, hero ? LV_ALIGN_CENTER : LV_ALIGN_BOTTOM_MID, 0, hero ? 54 : -2);
		} else {
			char detail[144];
			const char *summary = selected && mode == LAUNCH_LIST ? description(&node, detail, sizeof(detail)) : NULL;
			lv_obj_align(label, LV_ALIGN_LEFT_MID, 44, summary ? -7 : 0);
			if (summary) {
				lv_obj_t *sub = ui_label(box, UI_T_CAPTION, UI_C_TEXT_SECONDARY, summary);
				lv_obj_set_width(sub, UI_SCREEN_W - 86);
				lv_label_set_long_mode(sub, LV_LABEL_LONG_MODE_DOTS);
				lv_obj_align(sub, LV_ALIGN_LEFT_MID, 44, 10);
			}
		}
	}
	if (hero) {
		lv_obj_align(ui_icon(box, FW89_ICON_CARET_UP, UI_IS_INLINE, UI_C_TEXT_SECONDARY), LV_ALIGN_TOP_MID, 0, 14);
		lv_obj_align(ui_icon(box, FW89_ICON_CARET_DOWN, UI_IS_INLINE, UI_C_TEXT_SECONDARY), LV_ALIGN_BOTTOM_MID, 0, -14);
	} else if (!classic && !is_grid && pref(PREF_DIGITS)) {
		lv_obj_t *key = ui_label(box, UI_T_CAPTION, UI_C_TEXT_SECONDARY, launcher_slot_key(slot));
		lv_obj_align(key, LV_ALIGN_RIGHT_MID, -8, 0);
	}
	paint_badge(tile, &node, mode);
}

static void draw_tile(unsigned slot, enum launcher_view mode, bool selected) {
	paint_tile(&menu.tiles[slot], menu.first + slot, slot, mode, selected);
}

#ifdef SEVENCMOS_SYSTEM
static lv_area_t cell(fw89_screen *s, enum launcher_view mode, unsigned slot) {
	int cols = grid(mode) ? 3 : 1, rows = slots(mode) / cols;
	int height = ui_body_height(s), width = UI_SCREEN_W / cols, top = ui_body_top(s);
	int col = slot % cols, row = slot / cols;
	return (lv_area_t){col * width + 2, top + height * row / rows + 1, (col + 1) * width - 3,
	        top + height * (row + 1) / rows - 2};
}
#endif

#ifdef SEVENCMOS_SYSTEM
static lv_obj_t *plain_tile(
        fw89_screen *s, lv_obj_t *parent, unsigned index, unsigned slot, bool selected) {
	struct tile temp = {.box = ui_box(parent)};
	lv_area_t bounds = cell(s, view(), slot);
	lv_obj_set_size(temp.box, lv_area_get_width(&bounds), lv_area_get_height(&bounds));
	lv_obj_update_layout(temp.box);
	paint_tile(&temp, index, slot, view(), selected);
	return temp.box;
}
#endif

static void slide(fw89_screen *s, enum launcher_view mode, unsigned old, unsigned first,
        enum fw89_role role) {
#ifdef SEVENCMOS_SYSTEM
	if (!motion_enabled() || !ui_animations_on())
		return;
	int top = ui_body_top(s), bottom = top + ui_body_height(s);
	int delta = (int)menu.first - (int)first;
	bool back = role == FW89_ROLE_UP || role == FW89_ROLE_LEFT;
	if (mode == LAUNCH_HERO || (grid(mode) && delta) || abs(delta) > 1) {
		int dir = back ? -1 : 1;
		bool vertical = !grid(mode) && (role == FW89_ROLE_UP || role == FW89_ROLE_DOWN);
		ui_port_motion(
		        vertical ? 0 : dir * UI_SCREEN_W, vertical ? dir * (bottom - top) : 0, top, bottom);
		return;
	}
	lv_area_t from = cell(s, mode, old - first), to = cell(s, mode, menu.focus - menu.first);
	struct ui_cursor_rows rows = {
	        s, plain_tile, old, menu.focus, old - first, menu.focus - menu.first};
	ui_port_cursor(&from, &to, delta * (bottom - top) / (int)slots(mode), top, bottom, true, &rows);
#else
	(void)s; (void)mode; (void)old; (void)first; (void)role;
#endif
}

void ui_launcher_sample(fw89_screen *s, lv_obj_t *body) {
	unsigned selected = pref(PREF_INITIAL);
	int w = UI_SCREEN_W / 3, h = ui_body_height(s);
	ui_set_bg(body, UI_C_MENU_BACKGROUND, LV_OPA_COVER);
	size_t count;
	const struct launcher_node *nodes = launcher_factory(LAUNCH_ROOT, &count);
	char id[64];
	const char *pack = menu_pack(id);
	for (unsigned i = 0; i < count; i++) {
		int top = h * (int)(i / 3) / 4;
		int bottom = h * (int)(i / 3 + 1) / 4;
		lv_obj_t *tile = ui_box(body);
		lv_obj_set_pos(tile, (int)(i % 3) * w + 2, top + 1);
		lv_obj_set_size(tile, w - 4, bottom - top - 2);
		tile_background(tile, true, i == selected);
		ui_launcher_draw_icon(tile, &nodes[i], LAUNCH_CLASSIC, node_icon(&nodes[i]), pack,
		        pref(PREF_SIZE), i == selected, true, motion_enabled(), pref(PREF_SPEED));
	}
}

void ui_launcher_body(fw89_screen *s, lv_obj_t *body) {
	enum launcher_view mode = view();
	unsigned visible = slots(mode);
	unsigned columns = grid(mode) ? 3 : 1;
	unsigned rows = visible / columns;
	int width = UI_SCREEN_W / columns, height = ui_body_height(s);
	ui_set_bg(body, UI_C_MENU_BACKGROUND, LV_OPA_COVER);
	memset(menu.tiles, 0, sizeof(menu.tiles));
	if (!menu.count) {
		ui_empty_build(body, FW89_ICON_FOLDER_OPEN, ui_tr("launcher.empty"), NULL);
		return;
	}
	for (unsigned i = 0; i < visible && menu.first + i < menu.count; i++) {
		lv_obj_t *box = ui_box(body);
		int col = i % columns, row = i / columns;
		int top = height * row / rows, bottom = height * (row + 1) / rows;
		lv_obj_set_pos(box, col * width + 2, top + 1);
		lv_obj_set_size(box, width - 4, bottom - top - 2);
		lv_obj_update_layout(box);
		menu.tiles[i].box = box;
		draw_tile(i, mode, menu.first + i == menu.focus);
	}
}

void ui_launcher_badges(fw89_screen *s) {
	if (!s->bodyobj)
		return;
	enum launcher_view mode = view();
	for (unsigned i = 0; i < slots(mode) && menu.tiles[i].box; i++) {
		struct launcher_node node = node_at(menu.first + i);
		paint_badge(&menu.tiles[i], &node, mode);
	}
}

static void open_folder(fw89_screen *s, unsigned folder, const char *name) {
	if (menu.levels >= sizeof(menu.stack) / sizeof(*menu.stack)) {
		fw89_toast(ui_tr("launcher.depth"), FW89_ICON_WARNING);
		return;
	}
	if (menu.folder == LAUNCH_ROOT)
		menu.root_focus = menu.focus;
	menu.stack[menu.levels].folder = menu.folder;
	menu.stack[menu.levels].focus = menu.focus;
	strcpy(menu.stack[menu.levels++].caption, menu.caption);
	menu.folder = folder;
	snprintf(menu.caption, sizeof(menu.caption), "%s", name);
	menu.focus = menu.first = 0;
	fw89_screen_rebuild(s);
}

static void remember(void) {
	if (pref(PREF_REMEMBER) && menu.root_focus != (unsigned)pref(PREF_LAST))
		save_pref(PREF_LAST, menu.root_focus);
}

static int media_action(unsigned action) {
#ifdef SEVENCMOS_SYSTEM
	static const unsigned ops[] = {CM_TOGGLE, CM_NEXT, CM_PREV, CM_STOP};
	if (action == sizeof(ops) / sizeof(*ops))
		return ui_launcher_start("music", "queue");
	return action < sizeof(ops) / sizeof(*ops) ? ui_media_control(ops[action], 0) : -EINVAL;
#else
	if (action == 4)
		return ui_launcher_start("music", "queue");
	switch (action) {
	case 0: return fw89_media_play_pause();
	case 1: return fw89_media_next();
	case 2: return fw89_media_prev();
	case 3: return fw89_audio_stop();
	default: return -EINVAL;
	}
#endif
}

static void result_toast(int rc) {
	if (rc)
		fw89_toast(ui_tr(rc == -ELOOP ? "launcher.depth" : rc == -EPERM ? "launcher.protected" :
		                 "settings.failed"), FW89_ICON_WARNING);
}

static void move_to(fw89_screen *s, unsigned index) {
	if (index >= menu.fixed)
		return;
	struct launcher_node node = node_at(index);
	bool enter = node.kind == LAUNCH_FOLDER && menu.folder != LAUNCH_QUICK;
	unsigned parent = enter ? node.folder : menu.folder;
	unsigned other = enter ? 0 : menu.records[index].key;
	int rc = launcher_store_move(menu.moving, parent, other);
	result_toast(rc);
	if (!rc)
		menu.moving = 0;
	fw89_screen_rebuild(s);
}

static void open_node(fw89_screen *s, unsigned index) {
	if (index >= menu.count)
		return;
	if (menu.moving) {
		move_to(s, index);
		return;
	}
	menu.focus = index;
	if (menu.folder == LAUNCH_ROOT)
		menu.root_focus = index;
	struct launcher_node node = node_at(index);
	remember();
	if (node.kind == LAUNCH_FOLDER || node.kind == LAUNCH_COLLECTION) {
		char name[97];
		snprintf(name, sizeof(name), "%s", node_title(&node));
		open_folder(s, node.folder, name);
	}
	else if (node.kind == LAUNCH_ACTION)
		result_toast(media_action(0));
	else if (!node.target || ui_launcher_start(node.target, node.route)) {
		fw89_screen_rebuild(s);
		fw89_toast(ui_tr("launcher.unavailable"), FW89_ICON_INFO);
	}
}

static void choose_view(fw89_screen *s, int option) {
	if (option < 0 || option >= LAUNCH_VIEW_COUNT)
		return;
	if (!save_pref(PREF_VIEW, option))
		fw89_toast(ui_tr("settings.save_failed"), FW89_ICON_WARNING);
	fw89_screen_rebuild(s);
}

static void view_sheet(fw89_screen *s) {
	const char *labels[LAUNCH_VIEW_COUNT];
	for (unsigned i = 0; i < LAUNCH_VIEW_COUNT; i++)
		labels[i] = ui_tr(views[i]);
	fw89_sheet(s, ui_tr("ui.menu_view"), labels, LAUNCH_VIEW_COUNT, pref(PREF_VIEW), choose_view);
}

struct name_request {
	unsigned key, parent;
	char title[97];
};
static struct name_request next_name;

static bool save_name(fw89_screen *s, const char *name, const char **why) {
	const struct name_request *request = fw89_app_data(fw89_screen_app(s));
	if (strlen(name) >= sizeof(request->title) || !name[strspn(name, " ")] || strpbrk(name, "\n\r\t")) {
		*why = ui_tr("launcher.name_invalid");
		return false;
	}
	const struct launcher_node node = {"folder", name, NULL, NULL, LAUNCH_FOLDER, 0,
	        LAUNCH_NO_ART, FW89_ICON_FOLDER_SIMPLE};
	int rc = request->key ? launcher_store_rename(request->key, name) :
	                        launcher_store_add(request->parent, &node);
	if (rc)
		*why = ui_tr(rc == -ELOOP ? "launcher.depth" : "settings.failed");
	return !rc;
}

static int name_create(fw89_app *app) {
	struct name_request *request = malloc(sizeof(*request));
	if (!request)
		return -ENOMEM;
	*request = next_name;
	fw89_app_set_data(app, request);
	struct fw89_editor_def ed = {.title = ui_tr(request->key ? "launcher.rename" : "launcher.new_folder"),
	        .text = request->title, .max = 64, .done = save_name};
	return fw89_editor_push(app, &ed, NULL) ? 0 : -ENOMEM;
}

static void name_destroy(fw89_app *app) {
	free(fw89_app_data(app));
}

static void edit_name(unsigned key) {
	static const struct fw89_app_def naming = {.id = "menu-name", .name = "launcher.settings",
	        .icon = FW89_ICON_PENCIL_SIMPLE, .create = name_create, .destroy = name_destroy};
	next_name = (struct name_request){.key = key, .parent = menu.folder};
	if (key) {
		struct launcher_node node = node_at(menu.focus);
		snprintf(next_name.title, sizeof(next_name.title), "%s", node_title(&node));
	}
	result_toast(ui_launcher_session(&naming));
}

enum command {
	OPEN, VIEW, FIND, QUICK, ADD_QUICK, REMOVE, SWITCHER, SETTINGS, ORGANIZE, MOVE, PARENT,
	NEW_FOLDER, RENAME, FACTORY, MEDIA
};
static enum command actions[LAUNCH_SLOTS];

static void remove_confirmed(fw89_screen *s, bool confirmed) {
	if (!confirmed || !menu.stored || menu.focus >= menu.fixed)
		return;
	result_toast(launcher_store_remove(menu.records[menu.focus].key, true));
	fw89_screen_rebuild(s);
}

static void show_remove(fw89_screen *s) {
	struct launcher_node node = node_at(menu.focus);
	struct fw89_dialog d = {.icon = FW89_ICON_TRASH, .tone = FW89_TONE_WARN,
	        .title = ui_tr(node.kind == LAUNCH_FOLDER && menu.folder != LAUNCH_QUICK ?
	                       "launcher.dissolve" : "launcher.remove"),
	        .name = node_title(&node), .left = ui_tr("phone.delete"), .right = ui_tr("ui.cancel"),
	        .done = remove_confirmed};
	fw89_dialog_show(s, &d);
}

static void media_chosen(fw89_screen *s, int option) {
	(void)s;
	if (option >= 0)
		result_toast(media_action(option));
}

static void media_sheet(fw89_screen *s) {
	const char *opts[] = {ui_tr("launcher.toggle"), ui_tr("launcher.next"), ui_tr("launcher.previous"),
	        ui_tr("music.stream_stop"), ui_tr("music.queue")};
	fw89_sheet(s, ui_tr("launcher.player"), opts, 5, 0, media_chosen);
}

static void organization(fw89_screen *s);

static void options_chosen(fw89_screen *s, int option) {
	if (option < 0 || option >= LAUNCH_SLOTS)
		return;
	unsigned key = menu.stored && menu.focus < menu.fixed ? menu.records[menu.focus].key : 0;
	switch (actions[option]) {
		case OPEN: open_node(s, menu.focus); break;
		case VIEW: view_sheet(s); break;
		case FIND: ui_launcher_search(); break;
		case QUICK: open_folder(s, LAUNCH_QUICK, ui_tr("launcher.quick")); break;
		case ADD_QUICK: {
			struct launcher_node node = node_at(menu.focus);
			int rc = launcher_store_add(LAUNCH_QUICK, &node);
			result_toast(rc);
			if (!rc)
				fw89_toast(ui_tr("launcher.shortcut_saved"), FW89_ICON_CHECK);
			break;
		}
		case REMOVE: show_remove(s); break;
		case SWITCHER: ui_launcher_switcher(); break;
		case SETTINGS: ui_launcher_start("settings", "main-menu"); break;
		case ORGANIZE:
			if (!pref(PREF_CUSTOM) && !save_pref(PREF_CUSTOM, 1)) {
				result_toast(-EIO);
				break;
			}
			model();
			organization(s);
			break;
		case MOVE:
			menu.moving = key;
			fw89_screen_rebuild(s);
			break;
		case PARENT:
			if (menu.levels) {
				result_toast(launcher_store_move(key, menu.stack[menu.levels - 1].folder, 0));
				fw89_screen_rebuild(s);
			}
			break;
		case NEW_FOLDER: edit_name(0); break;
		case RENAME: if (key) edit_name(key); break;
		case FACTORY:
			result_toast(save_pref(PREF_CUSTOM, 0) ? 0 : -EIO);
			ui_launcher_enter();
			fw89_screen_rebuild(s);
			break;
		case MEDIA: media_sheet(s); break;
	}
}

static void action(const char **items, unsigned *n, enum command cmd, const char *label) {
	actions[*n] = cmd;
	items[(*n)++] = ui_tr(label);
}

static void organization(fw89_screen *s) {
	const char *items[LAUNCH_SLOTS];
	unsigned n = 0;
	if (menu.folder != LAUNCH_QUICK)
		action(items, &n, NEW_FOLDER, "launcher.new_folder");
	if (menu.stored && menu.focus < menu.fixed) {
		action(items, &n, MOVE, "launcher.move");
		if (menu.levels && menu.folder != LAUNCH_QUICK)
			action(items, &n, PARENT, "launcher.move_parent");
		action(items, &n, RENAME, "launcher.rename");
		action(items, &n, REMOVE, "launcher.remove_organize");
	}
	action(items, &n, FACTORY, "launcher.factory");
	fw89_sheet(s, ui_tr("launcher.organize"), items, n, 0, options_chosen);
}

static void options(fw89_screen *s) {
	const char *items[LAUNCH_SLOTS];
	unsigned n = 0;
	if (menu.moving)
		return;
	if (menu.count)
		action(items, &n, OPEN, "launcher.open");
	action(items, &n, VIEW, "ui.menu_view");
	action(items, &n, FIND, "launcher.find");
	struct launcher_node node = node_at(menu.focus);
	if (node.target && !strcmp(node.target, "music"))
		action(items, &n, MEDIA, "launcher.media_options");
	if (menu.folder != LAUNCH_QUICK) {
		action(items, &n, QUICK, "launcher.quick");
		if (node.id && node.folder != LAUNCH_QUICK)
			action(items, &n, ADD_QUICK, "launcher.add_quick");
	} else if (menu.count) {
		action(items, &n, REMOVE, "launcher.remove");
	}
	action(items, &n, ORGANIZE, "launcher.organize");
	action(items, &n, SWITCHER, "launcher.running");
	action(items, &n, SETTINGS, "launcher.settings");
	fw89_sheet(s, ui_tr("ui.options"), items, n, 0, options_chosen);
}

static unsigned step(unsigned current, unsigned count, int delta, bool cycle) {
	int next = (int)current + delta;
	if (next >= 0 && next < (int)count)
		return next;
	return cycle ? (next < 0 ? count - 1 : 0) : current;
}

static unsigned move_focus(enum launcher_view mode, enum fw89_role role) {
	bool cycle = pref(PREF_CYCLE);
	int sign = role == FW89_ROLE_UP || role == FW89_ROLE_LEFT ? -1 : 1;
	if (!grid(mode))
		return step(menu.focus, menu.count, sign, cycle);
	if (role == FW89_ROLE_LEFT || role == FW89_ROLE_RIGHT) {
		unsigned row = menu.focus / 3 * 3;
		unsigned length = menu.count - row > 3 ? 3 : menu.count - row;
		return row + step(menu.focus % 3, length, sign, cycle);
	}
	unsigned col = menu.focus % 3;
	unsigned rows = (menu.count + 2 - col) / 3;
	return col + 3 * step(menu.focus / 3, rows, sign, cycle);
}

bool ui_launcher_key(fw89_screen *s, const struct fw89_key *k) {
	if (k->type != FW89_KEY_PRESS && k->type != FW89_KEY_REPEAT)
		return false;
	bool press = k->type == FW89_KEY_PRESS;
	enum launcher_view mode = view();
	int slot = launcher_key_slot(k->code);
	if (slot >= 0 || k->role == FW89_ROLE_CENTER) {
		if (press) {
			unsigned first = mode == LAUNCH_HERO ? menu.focus / LAUNCH_SLOTS * LAUNCH_SLOTS : menu.first;
			if (menu.moving && slot >= 0 && first + slot < menu.count) {
				menu.focus = first + slot;
				fw89_screen_rebuild(s);
			} else if (slot < 0 || mode == LAUNCH_HERO || (unsigned)slot < slots(mode)) {
				open_node(s, slot < 0 ? menu.focus : first + slot);
			}
		}
		return true;
	}
	if (press && k->role == FW89_ROLE_SOFT_LEFT) {
		options(s);
		return true;
	}
	if (press && (k->role == FW89_ROLE_END || k->role == FW89_ROLE_SOFT_RIGHT)) {
		if (k->role == FW89_ROLE_END || (!menu.folder && !menu.moving)) {
			remember();
			ui_back(s);
		} else if (menu.moving) {
			menu.moving = 0;
			fw89_screen_rebuild(s);
		} else if (menu.levels) {
			unsigned i = --menu.levels;
			menu.folder = menu.stack[i].folder;
			menu.focus = menu.stack[i].focus;
			strcpy(menu.caption, menu.stack[i].caption);
			menu.first = 0;
			fw89_screen_rebuild(s);
		} else {
			remember();
			ui_back(s);
		}
		return true;
	}
	if (k->role < FW89_ROLE_UP || k->role > FW89_ROLE_RIGHT || !menu.count)
		return false;
	unsigned old = menu.focus, old_first = menu.first;
	menu.focus = move_focus(mode, k->role);
	if (menu.focus == old)
		return true;
	if (!menu.folder)
		menu.root_focus = menu.focus;
	viewport(mode);
	slide(s, mode, old, old_first, k->role);
	if (old_first != menu.first)
		fw89_screen_rebuild(s);
	else {
		draw_tile(old - menu.first, mode, false);
		draw_tile(menu.focus - menu.first, mode, true);
		title(s, mode);
		ui_changed();
	}
	return true;
}

static const char *const setting_names[] = {"launcher.view", "launcher.cycle", "launcher.animate",
        "launcher.digits", "launcher.badges", "launcher.running_mark", "launcher.remember",
        "launcher.initial", "launcher.icon_pack", "launcher.folder_view", "launcher.size", "launcher.speed",
        "launcher.custom"};

static const char *choice_name(unsigned id, unsigned choice) {
	static const char *const folder[] = {"launcher.compact", "launcher.symbian", "launcher.inherit"};
	static const char *const sizes[] = {"launcher.small", "launcher.medium", "launcher.large"};
	static const char *const speed[] = {"launcher.fast", "launcher.medium", "launcher.slow"};
	if (id == PREF_VIEW)
		return ui_tr(views[choice]);
	if (id == PREF_FOLDER)
		return ui_tr(folder[choice]);
	if (id == PREF_SIZE)
		return ui_tr(sizes[choice]);
	if (id == PREF_SPEED)
		return ui_tr(speed[choice]);
	size_t count;
	const struct launcher_node *root = launcher_factory(LAUNCH_ROOT, &count);
	return node_title(&root[choice]);
}

static bool pack_at(unsigned row, struct fw89_icon_theme *pack) {
	if (row)
		return fw89_icon_theme_at(FW89_APP_ICONS, row - 1, pack);
	*pack = (struct fw89_icon_theme){0};
	strcpy(pack->id, "inherit");
	snprintf(pack->name, sizeof(pack->name), "%s", ui_tr("launcher.icon_pack_apps"));
	return true;
}

static bool pack_import_done(fw89_screen *s, const char *path, void *ctx) {
	(void)ctx;
	if (fw89_icon_theme_install(FW89_APP_ICONS, path)) {
		fw89_toast(ui_tr("settings.iconpack_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(ui_tr("settings.iconpack_installed"), FW89_ICON_CHECK_CIRCLE);
	if (s)
		fw89_screen_rebuild(s);
	return true;
}

static void pack_row(fw89_screen *s, unsigned index, struct fw89_row *r) {
	(void)s;
	static struct fw89_icon_theme pack;
	unsigned count = fw89_icon_theme_count(FW89_APP_ICONS);
	if (index == count + 1) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_FILE;
		r->label = ui_tr("settings.iconpack_install");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (pack_at(index, &pack)) {
		char id[64];
		menu_pack_choice(id);
		r->label = pack.name;
		r->tail = FW89_TAIL_RADIO;
		r->on = !strcmp(id, pack.id);
	}
}

static void pack_build(fw89_screen *s) {
	char id[64];
	menu_pack_choice(id);
	unsigned count = fw89_icon_theme_count(FW89_APP_ICONS) + 1;
	unsigned focus = 0;
	struct fw89_icon_theme pack;
	for (unsigned i = 0; i < count; i++)
		if (pack_at(i, &pack) && !strcmp(pack.id, id)) {
			focus = i;
			break;
		}
	fw89_title(s, ui_tr("launcher.icon_pack"));
	fw89_list(s, count + 1, FW89_ROW_SINGLE, pack_row, focus);
	fw89_softkeys(s, NULL, FW89_ICON_CHECK, ui_tr("ui.back"));
}

static void pack_activate(fw89_screen *s, unsigned index) {
	unsigned count = fw89_icon_theme_count(FW89_APP_ICONS);
	if (index == count + 1) {
		struct fw89_folder_pick pick = {
		        .title = ui_tr("settings.iconpack_install"),
		        .start = "/card",
		        .done = pack_import_done,
		};
		fw89_file_pick(fw89_screen_app(s), &pick, s);
		return;
	}
	struct fw89_icon_theme pack;
	if (!pack_at(index, &pack))
		return;
	if (!prefs || fw89_settings_set_str(prefs, PREF_MENU_PACK, pack.id)) {
		fw89_toast(ui_tr("settings.save_failed"), FW89_ICON_WARNING);
		return;
	}
	fw89_screen_pop(s);
}

static const struct fw89_screen_def pack_def = {
        .id = "menu-icon-pack", .build = pack_build, .activate = pack_activate};

static void settings_row(fw89_screen *s, unsigned index, struct fw89_row *r) {
	(void)s;
	if (index == PREF_LAST) {
		r->label = ui_tr("launcher.preview");
		r->icon = FW89_ICON_SQUARES_FOUR;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (index == PREF_LAST - 1) {
		r->label = ui_tr("launcher.restore_factory");
		r->icon = FW89_ICON_TRASH;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	unsigned id = index + 1;
	r->label = ui_tr(setting_names[index]);
	if (id == PREF_ART) {
		static struct fw89_icon_theme pack;
		char chosen[64];
		menu_pack_choice(chosen);
		for (unsigned i = 0; pack_at(i, &pack); i++)
			if (!strcmp(pack.id, chosen))
				break;
		r->kind = FW89_ROW_DOUBLE;
		r->tail = FW89_TAIL_NEXT;
		r->sub = pack.name;
		return;
	}
	if (keys[index].type == FW89_SETTING_BOOL) {
		r->tail = FW89_TAIL_TOGGLE;
		r->on = pref(id);
	} else {
		r->tail = FW89_TAIL_NEXT;
		r->sub = choice_name(id, pref(id));
		r->kind = FW89_ROW_DOUBLE;
	}
}

static void settings_build(fw89_screen *s) {
	fw89_title(s, ui_tr("launcher.settings"));
	fw89_list(s, PREF_LAST + 1, -1, settings_row, 0);
	fw89_softkeys(s, NULL, FW89_ICON_CHECK, ui_tr("ui.back"));
}

static void save_choice(fw89_screen *s, int option) {
	if (option >= 0 && !save_pref(fw89_list_focus(s) + 1, option))
		fw89_toast(ui_tr("settings.save_failed"), FW89_ICON_WARNING);
	fw89_list_refresh(s);
}

static void reset_menu(fw89_screen *s, bool confirmed) {
	if (!confirmed)
		return;
	int rc = launcher_store_reset();
	if (!rc && !save_pref(PREF_CUSTOM, 0))
		rc = -EIO;
	result_toast(rc);
	ui_launcher_enter();
	fw89_list_refresh(s);
}

static void preview_build(fw89_screen *s) {
	fw89_title(s, ui_tr("launcher.preview"));
	s->body = UI_BODY_CUSTOM;
	s->custom = ui_launcher_sample;
	fw89_softkeys(s, NULL, FW89_ICON_NONE, ui_tr("ui.back"));
}

static const struct fw89_screen_def preview_def = {.id = "menu-preview", .build = preview_build};

static void settings_activate(fw89_screen *s, unsigned index) {
	unsigned id = index + 1;
	if (id == PREF_LAST + 1) {
		fw89_screen_push(fw89_screen_app(s), &preview_def, NULL);
		return;
	}
	if (id == PREF_LAST) {
		struct fw89_dialog dialog = {.icon = FW89_ICON_WARNING, .tone = FW89_TONE_WARN,
		        .title = ui_tr("launcher.restore_factory"), .text = ui_tr("launcher.restore_hint"),
		        .left = ui_tr("phone.delete"), .right = ui_tr("ui.cancel"), .done = reset_menu};
		fw89_dialog_show(s, &dialog);
		return;
	}
	if (id == PREF_ART) {
		fw89_screen_push(fw89_screen_app(s), &pack_def, NULL);
		return;
	}
	if (keys[index].type == FW89_SETTING_BOOL) {
		save_choice(s, !pref(id));
		return;
	}
	const char *choices[LAUNCH_SLOTS];
	unsigned count = keys[index].max + 1;
	for (unsigned i = 0; i < count; i++)
		choices[i] = choice_name(id, i);
	fw89_sheet(s, ui_tr(setting_names[index]), choices, count, pref(id), save_choice);
}

static const struct fw89_screen_def settings_def = {
        .id = "main-menu", .build = settings_build, .activate = settings_activate};

void fw89_launcher_settings_open(fw89_app *app) {
	fw89_screen_push(app, &settings_def, NULL);
}

void ui_launcher_search(void) {
	/* The old application-search session is not available in this app manager yet; the
	   current Apps app already lists every installed application. */
	ui_launcher_start("apps", NULL);
}
