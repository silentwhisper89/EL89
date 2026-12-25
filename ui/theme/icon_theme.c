/* SPDX-License-Identifier: MIT */
/*
 * Application icon packs: the stock font icons, the old 7cmOS Classic bitmap icons and
 * the old built-in Siemens and S40 menu packs. The pack API follows the old
 * fw89/icons_theme.h names. Only the application-icon group has packs for now; other
 * groups remain empty until their artwork is ported.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <fw89/icons_theme.h>
#include <fw89/settings.h>
#include <fw89/statusbar.h>

#include "ui/core.h"
#include "ui/icon7.h"
#include "ui/icon_packages.h"

struct icon_pack {
	const char *id;
	const char *label;
};

/* Only S40v3 is compiled in. The SX1/Nokia/Sony/7cmOS/Siemens sets are .el89icons packs. */
static const struct icon_pack packs[] = {
        {"builtin.s40v3.menu", "settings.iconpack_s40"},
};
#define PACK_COUNT (sizeof(packs) / sizeof(packs[0]))

static const struct icon_pack status_packs[UI_STATUS_BUILTIN_COUNT] = {
        {"builtin.status.s40v3", "S40v3"},
};
#define STATUS_PACK_COUNT UI_STATUS_BUILTIN_COUNT

static unsigned active_pack;
static char active_external[64];

static int pack_index(const char *id) {
	if (!id)
		return -1;
	for (unsigned i = 0; i < PACK_COUNT; i++)
		if (!strcmp(id, packs[i].id))
			return (int)i;
	return -1;
}

static int status_index(const char *id) {
	if (!id)
		return -1;
	for (unsigned i = 0; i < STATUS_PACK_COUNT; i++)
		if (!strcmp(id, status_packs[i].id))
			return (int)i;
	return -1;
}

bool ui_icon_pack_exists(enum fw89_icon_group group, const char *id) {
	if (group == FW89_APP_ICONS)
		return pack_index(id) >= 0 || ui_icon_packs_exists_kind(1, id);
	if (group == FW89_STATUS_ICONS)
		return status_index(id) >= 0 || ui_icon_packs_exists_kind(2, id);
	return false;
}

const char *ui_icon_selection(enum fw89_icon_group group) {
	if (group != FW89_APP_ICONS)
		return "inherit";
	return active_external[0] ? active_external : packs[active_pack].id;
}

static const struct fw89_setting icon_keys[] = {
        {1, FW89_SETTING_STR, "apps", 0, 64, 0, "builtin.s40v3.menu"},
};
static const struct fw89_settings_def icon_def = {
        .name = "ui-icon-theme", .version = 1, .keys = icon_keys, .count = 1};

void ui_icon_themes_restore(void) {
	ui_icon_packs_load();
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		return;
	char id[64] = {0};
	fw89_settings_get_str(st, 1, id, sizeof(id));
	fw89_settings_close(st);
	/* Old built-in selections map to the replacement packs.  Glyph now falls back to S40. */
	if (!strcmp(id, "builtin.glyph"))
		snprintf(id, sizeof(id), "%s", "builtin.s40v3.menu");
	else if (!strcmp(id, "builtin.classic"))
		snprintf(id, sizeof(id), "%s", "el89.classic.menu");
	else if (!strcmp(id, "builtin.menu-siemens"))
		snprintf(id, sizeof(id), "%s", "el89.siemens.menu");
	int index = pack_index(id);
	if (index >= 0) {
		active_pack = (unsigned)index;
		active_external[0] = 0;
	} else if (ui_icon_packs_exists(id) && !ui_icon_packs_preload(id)) {
		snprintf(active_external, sizeof(active_external), "%s", id);
	} else if (id[0]) {
		/* The saved pack is gone or damaged: the compiled S40v3 pack is the fallback. */
		active_pack = (unsigned)(PACK_COUNT - 1);
		active_external[0] = 0;
	}
}

static int store_selection(const char *id) {
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		return -errno ? -errno : -EIO;
	int rc = fw89_settings_set_str(st, 1, id);
	fw89_settings_close(st);
	return rc;
}

unsigned fw89_icon_theme_count(enum fw89_icon_group group) {
	if (group == FW89_APP_ICONS)
		return (unsigned)PACK_COUNT + ui_icon_packs_count_kind(1);
	if (group == FW89_STATUS_ICONS)
		return (unsigned)STATUS_PACK_COUNT + ui_icon_packs_count_kind(2);
	return 0;
}

bool fw89_icon_theme_at(enum fw89_icon_group group, unsigned row, struct fw89_icon_theme *out) {
	if (!out)
		return false;
	if (group == FW89_STATUS_ICONS) {
		if (row < STATUS_PACK_COUNT) {
			memset(out, 0, sizeof(*out));
			snprintf(out->id, sizeof(out->id), "%s", status_packs[row].id);
			snprintf(out->name, sizeof(out->name), "%s", status_packs[row].label);
			snprintf(out->version, sizeof(out->version), "1.0");
			out->installed = true;
			out->active = fw89_statusbar_icon_selected() == row;
			return true;
		}
		if (!ui_icon_packs_at_kind(2, row - STATUS_PACK_COUNT, out))
			return false;
		out->active = fw89_statusbar_icon_selected() == row;
		return true;
	}
	if (group != FW89_APP_ICONS)
		return false;
	if (row >= PACK_COUNT) {
		if (!ui_icon_packs_at(row - PACK_COUNT, out))
			return false;
		out->active = active_external[0] && !strcmp(out->id, active_external);
		return true;
	}
	memset(out, 0, sizeof(*out));
	snprintf(out->id, sizeof(out->id), "%s", packs[row].id);
	snprintf(out->name, sizeof(out->name), "%s", ui_tr(packs[row].label));
	snprintf(out->version, sizeof(out->version), "1.0");
	out->installed = true;
	out->active = !active_external[0] && row == active_pack;
	return true;
}

int fw89_icon_theme_select(enum fw89_icon_group group, const char *id) {
	if (group == FW89_STATUS_ICONS) {
		int index = status_index(id);
		if (index >= 0)
			return fw89_statusbar_icon_select((unsigned)index);
		unsigned i = 0;
		struct fw89_icon_theme info;
		while (ui_icon_packs_at_kind(2, i, &info)) {
			if (!strcmp(info.id, id))
				return fw89_statusbar_icon_select((unsigned)(STATUS_PACK_COUNT + i));
			i++;
		}
		return -ENOENT;
	}
	if (group != FW89_APP_ICONS)
		return -ENOSYS;
	int index = pack_index(id);
	int rc;
	if (index >= 0) {
		active_pack = (unsigned)index;
		active_external[0] = 0;
		rc = store_selection(packs[index].id);
		ui_rebuild_all();
		return rc;
	}
	if (!ui_icon_packs_exists(id))
		return -ENOENT;
	rc = ui_icon_packs_preload(id);
	if (rc)
		return rc;
	snprintf(active_external, sizeof(active_external), "%s", id);
	rc = store_selection(id);
	ui_rebuild_all();
	return rc;
}

int fw89_icon_theme_install(enum fw89_icon_group group, const char *path) {
	if (group == FW89_APP_ICONS)
		return ui_icon_packs_install_kind(1, path);
	if (group == FW89_STATUS_ICONS)
		return ui_icon_packs_install_kind(2, path);
	return -ENOSYS;
}

int fw89_icon_theme_remove(enum fw89_icon_group group, const char *id) {
	if (group == FW89_STATUS_ICONS) {
		if (status_index(id) >= 0)
			return -ENOSYS;
		if (!ui_icon_packs_exists_kind(2, id))
			return -ENOENT;
		unsigned selected = fw89_statusbar_icon_selected();
		unsigned row = 0;
		struct fw89_icon_theme info;
		while (ui_icon_packs_at_kind(2, row, &info) && strcmp(info.id, id))
			row++;
		bool was_active = selected == STATUS_PACK_COUNT + row;
		int rc = ui_icon_packs_remove_kind(2, id);
		if (rc)
			return rc;
		if (was_active)
			rc = fw89_statusbar_icon_select((unsigned)(STATUS_PACK_COUNT - 1));
		ui_rebuild_all();
		return rc;
	}
	if (group != FW89_APP_ICONS)
		return -ENOSYS;
	if (pack_index(id) >= 0)
		return -ENOSYS;
	if (!ui_icon_packs_exists(id))
		return -ENOENT;
	bool was_active = active_external[0] && !strcmp(active_external, id);
	int rc = ui_icon_packs_remove(id);
	if (rc)
		return rc;
	if (was_active) {
		active_external[0] = 0;
		active_pack = (unsigned)(PACK_COUNT - 1);
		rc = store_selection(packs[active_pack].id);
	}
	ui_rebuild_all();
	return rc;
}

static const char *icon_semantic(const char *id) {
	if (!strcmp(id, "messages"))
		return "sms";
	if (!strcmp(id, "world_time"))
		return "world-time";
	if (!strcmp(id, "date_calc"))
		return "date-calc";
	if (!strcmp(id, "sim_services"))
		return "sim-services";
	if (!strcmp(id, "apps"))
		return "menu.installed";
	if (!strcmp(id, "gallery"))
		return "pictures";
	if (!strcmp(id, "video"))
		return "camera";
	if (!strcmp(id, "documents"))
		return "files";
	if (!strcmp(id, "viewer"))
		return "pictures";
	if (!strcmp(id, "speeddial"))
		return "calls";
	if (!strcmp(id, "terminal"))
		return "files";
	if (!strcmp(id, "developer") || !strcmp(id, "cellmon"))
		return "settings";
	if (!strcmp(id, "radio"))
		return "music";
	return id;
}

static const char *modern_key(const char *key, char *buf, size_t cap) {
	if (!strncmp(key, "menu.", 5))
		snprintf(buf, cap, "%s", key);
	else
		snprintf(buf, cap, "app.org.7cmos.%s", key);
	return buf;
}

/* The keys a 7cmOS pack may use for an EL89 app or folder. The raw id comes first:
   7cmOS packs have distinct art for e.g. messages and terminal, while EL89's older
   packs used one shared semantic key. */
static unsigned seven_keys(const char *id, const char *keys[4], char raw[128], char sem[128],
        char alias[128]) {
	unsigned n = 0;
	if (!strncmp(id, "menu.", 5)) {
		snprintf(raw, 128, "%s", id);
	} else {
		size_t at = (size_t)snprintf(raw, 128, "app.org.7cmos.");
		for (const char *c = id; *c && at + 1 < 128; c++)
			raw[at++] = *c == '_' ? '-' : *c;
		raw[at] = '\0';
	}
	keys[n++] = raw;
	modern_key(icon_semantic(id), sem, 128);
	if (strcmp(sem, raw))
		keys[n++] = sem;
	const char *extra = NULL;
	if (!strcmp(id, "apps"))
		extra = "store";
	else if (!strcmp(id, "gallery"))
		extra = "pictures";
	else if (!strcmp(id, "messages"))
		extra = "sms";
	else if (!strcmp(id, "midlet"))
		extra = "j2me";
	else if (!strcmp(id, "simmenu") || !strcmp(id, "sim_services"))
		extra = "sim-services";
	else if (!strcmp(id, "speeddial"))
		extra = "contacts";
	if (extra) {
		snprintf(alias, 128, "app.org.7cmos.%s", extra);
		if (strcmp(alias, raw) && strcmp(alias, sem))
			keys[n++] = alias;
	}
	return n;
}

const lv_image_dsc_t *ui_icon_pack_image_for_ex(const char *pack, const char *id, bool compact,
        bool *mono) {
	if (mono)
		*mono = false;
	if (!id || !pack)
		return NULL;
	const char *effective = pack;
	if (!strcmp(pack, "inherit"))
		effective = ui_icon_selection(FW89_APP_ICONS);
	const char *key = icon_semantic(id);
	char full[128];
	bool s40_mono = false;
	modern_key(key, full, sizeof(full));
	unsigned size = compact ? 28 : 40;
	if (!strcmp(effective, "builtin.s40v3.menu"))
		return ui_builtin_launcher(effective, full, size, &s40_mono);
	if (icon7_exists(effective)) {
		char raw[128], sem[128], alias[128];
		const char *keys[4];
		unsigned n = seven_keys(id, keys, raw, sem, alias);
		bool pack_mono = false;
		const lv_image_dsc_t *art = icon7_image(effective, keys, n, size, &pack_mono);
		if (art) {
			if (mono)
				*mono = pack_mono;
			return art;
		}
		return ui_builtin_launcher("builtin.s40v3.menu", full, size, &s40_mono);
	}
	if (ui_icon_packs_exists(effective)) {
		const lv_image_dsc_t *art = ui_icon_packs_image(effective, full, size);
		if (art)
			return art;
		return ui_builtin_launcher("builtin.s40v3.menu", full, size, &s40_mono);
	}
	return NULL;
}

const lv_image_dsc_t *ui_icon_pack_image_for(const char *pack, const char *id, bool compact) {
	return ui_icon_pack_image_for_ex(pack, id, compact, NULL);
}

bool ui_icon_pack_animation_for(const char *pack, const char *id, bool compact,
        struct ui_icon_animation *out, bool *mono) {
	if (mono)
		*mono = false;
	if (!out || !id || !pack)
		return false;
	const char *effective = pack;
	if (!strcmp(pack, "inherit"))
		effective = ui_icon_selection(FW89_APP_ICONS);
	if (!icon7_exists(effective))
		return false;
	char raw[128], sem[128], alias[128];
	const char *keys[4];
	unsigned n = seven_keys(id, keys, raw, sem, alias);
	struct icon7_animation a;
	if (!icon7_animation(effective, keys, n, compact ? 28 : 40, &a))
		return false;
	for (unsigned i = 0; i < a.count && i < UI_ICON_FRAMES_MAX; i++)
		out->frames[i] = a.frames[i];
	out->count = a.count;
	out->fps = a.fps;
	if (mono)
		*mono = icon7_mono(effective);
	return true;
}

const lv_image_dsc_t *ui_icon_pack_image(const char *id, bool compact) {
	return ui_icon_pack_image_for("inherit", id, compact);
}
