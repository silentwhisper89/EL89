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

#include "ui/core.h"
#include "ui/icon_packages.h"

extern const lv_image_dsc_t *ui_classic_image(const char *id, bool compact);

struct icon_pack {
	const char *id;
	const char *label;
};

static const struct icon_pack packs[] = {
        {"builtin.glyph", "settings.iconpack_glyph"},
        {"builtin.classic", "settings.iconpack_classic"},
        {"builtin.menu-siemens", "settings.iconpack_siemens"},
        {"builtin.s40v3.menu", "settings.iconpack_s40"},
};
#define PACK_COUNT (sizeof(packs) / sizeof(packs[0]))

static unsigned active_pack;

static int pack_index(const char *id) {
	if (!id)
		return -1;
	for (unsigned i = 0; i < PACK_COUNT; i++)
		if (!strcmp(id, packs[i].id))
			return (int)i;
	return -1;
}

bool ui_icon_pack_exists(enum fw89_icon_group group, const char *id) {
	return group == FW89_APP_ICONS && pack_index(id) >= 0;
}

const char *ui_icon_selection(enum fw89_icon_group group) {
	return group == FW89_APP_ICONS ? packs[active_pack].id : "inherit";
}

static const struct fw89_setting icon_keys[] = {
        {1, FW89_SETTING_STR, "apps", 0, 64, 0, "builtin.s40v3.menu"},
};
static const struct fw89_settings_def icon_def = {
        .name = "ui-icon-theme", .version = 1, .keys = icon_keys, .count = 1};

void ui_icon_themes_restore(void) {
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		return;
	char id[64] = {0};
	fw89_settings_get_str(st, 1, id, sizeof(id));
	int index = pack_index(id);
	if (index >= 0)
		active_pack = (unsigned)index;
	fw89_settings_close(st);
}

unsigned fw89_icon_theme_count(enum fw89_icon_group group) {
	return group == FW89_APP_ICONS ? (unsigned)PACK_COUNT : 0;
}

bool fw89_icon_theme_at(enum fw89_icon_group group, unsigned row, struct fw89_icon_theme *out) {
	if (group != FW89_APP_ICONS || row >= PACK_COUNT || !out)
		return false;
	memset(out, 0, sizeof(*out));
	snprintf(out->id, sizeof(out->id), "%s", packs[row].id);
	snprintf(out->name, sizeof(out->name), "%s", ui_tr(packs[row].label));
	snprintf(out->version, sizeof(out->version), "1.0");
	out->installed = true;
	out->active = row == active_pack;
	return true;
}

int fw89_icon_theme_select(enum fw89_icon_group group, const char *id) {
	if (group != FW89_APP_ICONS)
		return -ENOSYS;
	int index = pack_index(id);
	if (index < 0)
		return -ENOENT;
	active_pack = (unsigned)index;
	int rc = 0;
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		rc = -errno ? -errno : -EIO;
	else {
		rc = fw89_settings_set_str(st, 1, packs[index].id);
		fw89_settings_close(st);
	}
	ui_rebuild_all();
	return rc;
}

int fw89_icon_theme_remove(enum fw89_icon_group group, const char *id) {
	(void)group;
	(void)id;
	return -ENOSYS;
}

bool ui_icon_pack_classic(void) {
	return active_pack == 1;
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

static const char *classic_asset(const char *key) {
	if (!strncmp(key, "menu.", 5)) {
		const char *subject = key + 5;
		if (!strcmp(subject, "organizer"))
			return "calendar";
		if (!strcmp(subject, "installed"))
			return "package";
		if (!strcmp(subject, "folder"))
			return "files";
		return subject;
	}
	return key;
}

static const char *modern_key(const char *key, char *buf, size_t cap) {
	if (!strncmp(key, "menu.", 5))
		snprintf(buf, cap, "%s", key);
	else
		snprintf(buf, cap, "app.org.7cmos.%s", key);
	return buf;
}

const lv_image_dsc_t *ui_icon_pack_image_for(const char *pack, const char *id, bool compact) {
	if (!id || !pack)
		return NULL;
	const char *effective = pack;
	if (!strcmp(pack, "inherit"))
		effective = ui_icon_selection(FW89_APP_ICONS);
	const char *key = icon_semantic(id);
	if (!strcmp(effective, "builtin.classic"))
		return ui_classic_image(classic_asset(key), compact);
	if (!strcmp(effective, "builtin.menu-siemens") ||
	        !strcmp(effective, "builtin.s40v3.menu")) {
		char full[128];
		bool mono = false;
		modern_key(key, full, sizeof(full));
		return ui_builtin_launcher(effective, full, compact ? 28 : 40, &mono);
	}
	return NULL;
}

const lv_image_dsc_t *ui_icon_pack_image(const char *id, bool compact) {
	return ui_icon_pack_image_for("inherit", id, compact);
}
