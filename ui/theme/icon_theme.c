/* SPDX-License-Identifier: MIT */
/*
 * Application icon packs: the stock font icons and the old 7cmOS Classic bitmap icons.
 * The pack API follows the old fw89/icons_theme.h names. Only the application-icon group
 * has packs for now; other groups remain empty until their artwork is ported.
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
        {1, FW89_SETTING_STR, "apps", 0, 64, 0, "builtin.glyph"},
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

const lv_image_dsc_t *ui_icon_pack_image_for(const char *pack, const char *id, bool compact) {
	if (!id || !pack)
		return NULL;
	bool classic = !strcmp(pack, "builtin.classic") ||
	               (!strcmp(pack, "inherit") && ui_icon_pack_classic());
	if (!classic)
		return NULL;
	const char *asset = id;
	if (!strcmp(id, "messages"))
		asset = "sms";
	else if (!strcmp(id, "world_time"))
		asset = "world-time";
	else if (!strcmp(id, "date_calc"))
		asset = "date-calc";
	else if (!strcmp(id, "sim_services"))
		asset = "sim-services";
	return ui_classic_image(asset, compact);
}

const lv_image_dsc_t *ui_icon_pack_image(const char *id, bool compact) {
	return ui_icon_pack_image_for(ui_icon_pack_classic() ? "builtin.classic" : "builtin.glyph",
	        id, compact);
}
