/* SPDX-License-Identifier: MIT */
/*
 * Application icon packs: the stock font icons, the old 7cmOS Classic bitmap icons and
 * the old built-in Siemens and S40 menu packs. The pack API follows the old
 * fw89/icons_theme.h names. Only the application-icon group has packs for now; other
 * groups remain empty until their artwork is ported.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <fw89/icons.h>
#include <fw89/icons_theme.h>
#include <fw89/settings.h>
#include <fw89/statusbar.h>

#include "ui/core.h"
#include "ui/icon7.h"
#include "ui/icon_packages.h"

/* The name 7cmOS gives each FW89 icon: FW89_ICON_GEAR_SIX is system.gear-six. */
static const char *const icon7_names[] = {
#include "icon7_names.inc"
};
_Static_assert(sizeof(icon7_names) / sizeof(icon7_names[0]) == FW89_ICON_COUNT,
        "icon7_names.inc lags sdk/include/fw89/icons.h");

#define ICON7_SYSTEM_DEFAULT "builtin.s40v3.system"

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
static char active_system[FW89_ICON_PACK_ID_MAX];
static char active_status7[FW89_ICON_PACK_ID_MAX];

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
	if (group == FW89_SYSTEM_ICONS)
		return id && (!strcmp(id, ICON7_SYSTEM_DEFAULT) || icon7_exists_group(ICON7_SYSTEM, id));
	if (group == FW89_STATUS_ICONS)
		return status_index(id) >= 0 || ui_icon_packs_exists_kind(2, id);
	return false;
}

const char *ui_icon_selection(enum fw89_icon_group group) {
	if (group == FW89_APP_ICONS)
		return active_external[0] ? active_external : packs[active_pack].id;
	if (group == FW89_SYSTEM_ICONS)
		return active_system[0] ? active_system : ICON7_SYSTEM_DEFAULT;
	return "inherit";
}

static const struct fw89_setting icon_keys[] = {
        {1, FW89_SETTING_STR, "apps", 0, 64, 0, "builtin.s40v3.menu"},
        {2, FW89_SETTING_STR, "system", 0, 64, 0, ""},
        {3, FW89_SETTING_STR, "status7", 0, 64, 0, ""},
};
static const struct fw89_settings_def icon_def = {
        .name = "ui-icon-theme", .version = 1, .keys = icon_keys, .count = 3};

void ui_icon_themes_restore(void) {
	ui_icon_packs_load();
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		return;
	char id[64] = {0}, system[FW89_ICON_PACK_ID_MAX] = {0};
	char status7[FW89_ICON_PACK_ID_MAX] = {0};
	fw89_settings_get_str(st, 1, id, sizeof(id));
	fw89_settings_get_str(st, 2, system, sizeof(system));
	fw89_settings_get_str(st, 3, status7, sizeof(status7));
	fw89_settings_close(st);
	active_system[0] = 0;
	if (icon7_exists_group(ICON7_SYSTEM, system) &&
	        !icon7_preload_group(ICON7_SYSTEM, system))
		snprintf(active_system, sizeof(active_system), "%s", system);
	active_status7[0] = 0;
	if (icon7_exists_group(ICON7_STATUS, status7) &&
	        !icon7_preload_group(ICON7_STATUS, status7))
		snprintf(active_status7, sizeof(active_status7), "%s", status7);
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

static int store_key(uint16_t key, const char *id) {
	fw89_settings *st = fw89_settings_open(&icon_def);
	if (!st)
		return -errno ? -errno : -EIO;
	int rc = fw89_settings_set_str(st, key, id);
	fw89_settings_close(st);
	return rc;
}

static int store_selection(const char *id) {
	return store_key(1, id);
}

unsigned fw89_icon_theme_count(enum fw89_icon_group group) {
	if (group == FW89_APP_ICONS)
		return (unsigned)PACK_COUNT + ui_icon_packs_count_kind(1);
	if (group == FW89_SYSTEM_ICONS)
		return 1 + icon7_count_group(ICON7_SYSTEM);
	if (group == FW89_STATUS_ICONS)
		return (unsigned)STATUS_PACK_COUNT + ui_icon_packs_count_kind(2) +
		       icon7_count_group(ICON7_STATUS);
	return 0;
}

bool fw89_icon_theme_at(enum fw89_icon_group group, unsigned row, struct fw89_icon_theme *out) {
	if (!out)
		return false;
	if (group == FW89_SYSTEM_ICONS) {
		if (!row) {
			memset(out, 0, sizeof(*out));
			snprintf(out->id, sizeof(out->id), "%s", ICON7_SYSTEM_DEFAULT);
			snprintf(out->name, sizeof(out->name), "%s",
			        ui_tr("settings.iconpack_s40"));
			snprintf(out->version, sizeof(out->version), "1.0");
			out->installed = true;
			out->active = !active_system[0];
			return true;
		}
		if (!icon7_at_group(ICON7_SYSTEM, row - 1, out))
			return false;
		out->active = active_system[0] && !strcmp(out->id, active_system);
		return true;
	}
	if (group == FW89_STATUS_ICONS) {
		if (row < STATUS_PACK_COUNT) {
			memset(out, 0, sizeof(*out));
			snprintf(out->id, sizeof(out->id), "%s", status_packs[row].id);
			snprintf(out->name, sizeof(out->name), "%s", status_packs[row].label);
			snprintf(out->version, sizeof(out->version), "1.0");
			out->installed = true;
			out->active = !active_status7[0] && fw89_statusbar_icon_selected() == row;
			return true;
		}
		unsigned external = ui_icon_packs_count_kind(2);
		if (row < STATUS_PACK_COUNT + external) {
			if (!ui_icon_packs_at_kind(2, row - STATUS_PACK_COUNT, out))
				return false;
			out->active = !active_status7[0] &&
			        fw89_statusbar_icon_selected() == row;
			return true;
		}
		if (!icon7_at_group(ICON7_STATUS,
		            row - STATUS_PACK_COUNT - external, out))
			return false;
		out->active = active_status7[0] && !strcmp(out->id, active_status7);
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
	if (group == FW89_SYSTEM_ICONS) {
		if (!id || !strcmp(id, ICON7_SYSTEM_DEFAULT) || !id[0]) {
			active_system[0] = 0;
			int rc = store_key(2, "");
			ui_rebuild_all();
			return rc;
		}
		if (!icon7_exists_group(ICON7_SYSTEM, id))
			return -ENOENT;
		int rc = icon7_preload_group(ICON7_SYSTEM, id);
		if (rc)
			return rc;
		snprintf(active_system, sizeof(active_system), "%s", id);
		rc = store_key(2, id);
		ui_rebuild_all();
		return rc;
	}
	if (group == FW89_STATUS_ICONS) {
		if (!id)
			return -EINVAL;
		int index = status_index(id);
		if (index >= 0) {
			active_status7[0] = 0;
			int rc = store_key(3, "");
			if (rc)
				return rc;
			return fw89_statusbar_icon_select((unsigned)index);
		}
		unsigned i = 0;
		struct fw89_icon_theme info;
		while (ui_icon_packs_at_kind(2, i, &info)) {
			if (!strcmp(info.id, id)) {
				active_status7[0] = 0;
				int rc = store_key(3, "");
				if (rc)
					return rc;
				return fw89_statusbar_icon_select((unsigned)(STATUS_PACK_COUNT + i));
			}
			i++;
		}
		if (icon7_exists_group(ICON7_STATUS, id)) {
			int rc = icon7_preload_group(ICON7_STATUS, id);
			if (rc)
				return rc;
			rc = fw89_statusbar_icon_select(0);
			if (rc)
				return rc;
			snprintf(active_status7, sizeof(active_status7), "%s", id);
			rc = store_key(3, id);
			ui_rebuild_all();
			return rc;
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
	if (group == FW89_SYSTEM_ICONS)
		return icon7_install_group(ICON7_SYSTEM, path);
	if (group == FW89_STATUS_ICONS) {
		int rc = icon7_install_group(ICON7_STATUS, path);
		if (!rc)
			return 0;
		return ui_icon_packs_install_kind(2, path);
	}
	return -ENOSYS;
}

int fw89_icon_theme_remove(enum fw89_icon_group group, const char *id) {
	if (group == FW89_SYSTEM_ICONS) {
		if (!id || !strcmp(id, ICON7_SYSTEM_DEFAULT))
			return -ENOSYS;
		if (!icon7_exists_group(ICON7_SYSTEM, id))
			return -ENOENT;
		bool was = active_system[0] && !strcmp(active_system, id);
		int rc = icon7_remove_group(ICON7_SYSTEM, id);
		if (rc)
			return rc;
		if (was) {
			active_system[0] = 0;
			rc = store_key(2, "");
		}
		ui_rebuild_all();
		return rc;
	}
	if (group == FW89_STATUS_ICONS) {
		if (!id)
			return -EINVAL;
		if (icon7_exists_group(ICON7_STATUS, id)) {
			bool was = active_status7[0] && !strcmp(active_status7, id);
			int rc = icon7_remove_group(ICON7_STATUS, id);
			if (rc)
				return rc;
			if (was) {
				active_status7[0] = 0;
				rc = store_key(3, "");
				if (!rc)
					rc = fw89_statusbar_icon_select(0);
			}
			ui_rebuild_all();
			return rc;
		}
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

static bool icon7_group_of(enum fw89_icon_group group, enum icon7_group *out) {
	if (group == FW89_APP_ICONS)
		*out = ICON7_APPS;
	else if (group == FW89_SYSTEM_ICONS)
		*out = ICON7_SYSTEM;
	else if (group == FW89_STATUS_ICONS)
		*out = ICON7_STATUS;
	else
		return false;
	return true;
}

static bool compiled_details(enum fw89_icon_group group, const char *id,
        struct fw89_icon_theme_info *out) {
	if (!id || !out)
		return false;
	if (group == FW89_APP_ICONS) {
		for (unsigned i = 0; i < PACK_COUNT; i++)
			if (!strcmp(id, packs[i].id)) {
				memset(out, 0, sizeof(*out));
				snprintf(out->id, sizeof(out->id), "%s", packs[i].id);
				snprintf(out->name, sizeof(out->name), "%s", ui_tr(packs[i].label));
				snprintf(out->version, sizeof(out->version), "%s", "1.0");
				out->group = group;
				return true;
			}
	} else if (group == FW89_SYSTEM_ICONS) {
		if (!strcmp(id, ICON7_SYSTEM_DEFAULT)) {
			memset(out, 0, sizeof(*out));
			snprintf(out->id, sizeof(out->id), "%s", ICON7_SYSTEM_DEFAULT);
			snprintf(out->name, sizeof(out->name), "%s", ui_tr("settings.iconpack_s40"));
			snprintf(out->version, sizeof(out->version), "%s", "1.0");
			out->group = group;
			return true;
		}
	} else if (group == FW89_STATUS_ICONS) {
		for (unsigned i = 0; i < STATUS_PACK_COUNT; i++)
			if (!strcmp(id, status_packs[i].id)) {
				memset(out, 0, sizeof(*out));
				snprintf(out->id, sizeof(out->id), "%s", status_packs[i].id);
				snprintf(out->name, sizeof(out->name), "%s", status_packs[i].label);
				snprintf(out->version, sizeof(out->version), "%s", "1.0");
				out->group = group;
				return true;
			}
	}
	return false;
}

static void copy_pack_details(const struct fw89_icon_pack_info *src,
        struct fw89_icon_theme_info *out) {
	memset(out, 0, sizeof(*out));
	snprintf(out->id, sizeof(out->id), "%s", src->id);
	snprintf(out->name, sizeof(out->name), "%s", src->name);
	snprintf(out->version, sizeof(out->version), "%s", src->version);
	snprintf(out->author, sizeof(out->author), "%s", src->author);
	snprintf(out->licence, sizeof(out->licence), "%s", src->licence);
	snprintf(out->fallback, sizeof(out->fallback), "%s", src->fallback);
	out->group = (enum fw89_icon_group)src->group;
	out->images = src->images;
	out->animations = src->animations;
}

int fw89_icon_theme_file_info(const char *path, struct fw89_icon_theme_info *out) {
	if (!path || !*path || !out)
		return -EINVAL;
	struct ui_pack *p = NULL;
	int rc = ui_pack_open(path, &p);
	if (rc)
		return rc;
	if ((unsigned)p->info.group >= ICON7_GROUPS)
		rc = -EINVAL;
	else
		copy_pack_details(&p->info, out);
	ui_pack_close(p);
	return rc;
}

int fw89_icon_theme_info(enum fw89_icon_group group, const char *id,
        struct fw89_icon_theme_info *out) {
	if (!id || !*id || !out || (unsigned)group >= FW89_ICON_GROUPS)
		return -EINVAL;
	if (compiled_details(group, id, out))
		return 0;
	if (group == FW89_APP_ICONS && ui_icon_packs_info_kind(1, id, out))
		return 0;
	if (group == FW89_STATUS_ICONS && ui_icon_packs_info_kind(2, id, out))
		return 0;
	enum icon7_group ic7;
	if (icon7_group_of(group, &ic7)) {
		char path[512];
		if (icon7_path_group(ic7, id, path, sizeof(path))) {
			struct ui_pack *p = NULL;
			int rc = ui_pack_open(path, &p);
			if (rc)
				return rc;
			if (p->info.group != ic7)
				rc = -EBADMSG;
			else
				copy_pack_details(&p->info, out);
			ui_pack_close(p);
			return rc;
		}
	}
	return -ENOENT;
}

bool fw89_icon_theme_builtin(enum fw89_icon_group group, const char *id) {
	struct fw89_icon_theme_info info;
	if (compiled_details(group, id, &info))
		return true;
	enum icon7_group ic7;
	return id && icon7_group_of(group, &ic7) && icon7_exists_group(ic7, id) &&
	       icon7_builtin_id(id);
}

static bool export_source(enum fw89_icon_group group, const char *id, char *path, size_t len,
        const char **ext) {
	if (group == FW89_APP_ICONS && ui_icon_packs_path_kind(1, id, path, len)) {
		*ext = ".el89icons";
		return true;
	}
	if (group == FW89_STATUS_ICONS && ui_icon_packs_path_kind(2, id, path, len)) {
		*ext = ".el89icons";
		return true;
	}
	enum icon7_group ic7;
	if (icon7_group_of(group, &ic7) && icon7_path_group(ic7, id, path, len)) {
		*ext = ".7cicons";
		return true;
	}
	return false;
}

static int export_copy(const char *src, const char *folder, const char *id, const char *ext,
        char *path, size_t len) {
	if (!folder || !*folder || !id || !*id)
		return -EINVAL;
	int in = open(src, O_RDONLY);
	if (in < 0)
		return -errno;
	for (unsigned n = 0; n < 100; n++) {
		char dest[512];
		int w = n ? snprintf(dest, sizeof(dest), "%s/%s-%u%s", folder, id, n, ext)
		          : snprintf(dest, sizeof(dest), "%s/%s%s", folder, id, ext);
		if (w < 0 || (size_t)w >= sizeof(dest)) {
			close(in);
			return -ENAMETOOLONG;
		}
		if (path && len && strlen(dest) + 1 > len) {
			close(in);
			return -ENAMETOOLONG;
		}
		int out = open(dest, O_WRONLY | O_CREAT | O_EXCL, 0600);
		if (out < 0) {
			if (errno == EEXIST)
				continue;
			int rc = -errno;
			close(in);
			return rc;
		}
		int rc = 0;
		char buf[1024];
		while (!rc) {
			ssize_t got = read(in, buf, sizeof(buf));
			if (got < 0) {
				if (errno == EINTR)
					continue;
				rc = -errno;
				break;
			}
			if (!got)
				break;
			size_t done = 0;
			while (done < (size_t)got) {
				ssize_t wrote = write(out, buf + done, (size_t)got - done);
				if (wrote < 0) {
					if (errno == EINTR)
						continue;
					rc = -errno;
					break;
				}
				if (!wrote) {
					rc = -EIO;
					break;
				}
				done += (size_t)wrote;
			}
		}
		if (close(in) && !rc)
			rc = -errno;
		if (close(out) && !rc)
			rc = -errno;
		if (rc) {
			unlink(dest);
			return rc;
		}
		if (path && len)
			snprintf(path, len, "%s", dest);
		return 0;
	}
	close(in);
	return -EEXIST;
}

int fw89_icon_theme_export(enum fw89_icon_group group, const char *id, const char *folder,
        char *path, size_t len) {
	if (!id || !*id || (unsigned)group >= FW89_ICON_GROUPS)
		return -EINVAL;
	struct fw89_icon_theme_info info;
	if (compiled_details(group, id, &info))
		return -ENOENT;
	char src[512];
	const char *ext = "";
	if (!export_source(group, id, src, sizeof(src), &ext))
		return -ENOENT;
	return export_copy(src, folder, id, ext, path, len);
}

static const lv_image_dsc_t *icon7_pack_icon(enum icon7_group group, const char *pack,
        uint16_t icon, unsigned size, bool *mono) {
	unsigned index = icon & ~FW89_ICON_FILL;
	if (index >= FW89_ICON_COUNT || !pack || !pack[0])
		return NULL;
	char key[80];
	snprintf(key, sizeof(key), "%s.%s",
	        group == ICON7_SYSTEM ? "system" : "status", icon7_names[index]);
	const char *keys[] = {key};
	return icon7_image_group(group, pack, keys, 1, size, mono);
}

const lv_image_dsc_t *ui_icon7_system_image(uint16_t icon, unsigned size, bool *mono) {
	return icon7_pack_icon(ICON7_SYSTEM, active_system, icon, size, mono);
}

const lv_image_dsc_t *ui_icon7_status_image(uint16_t icon, unsigned size, bool *mono) {
	return icon7_pack_icon(ICON7_STATUS, active_status7, icon, size, mono);
}

const lv_image_dsc_t *ui_icon7_system_image_for(const char *pack, uint16_t icon, unsigned size,
        bool *mono) {
	return icon7_pack_icon(ICON7_SYSTEM, pack, icon, size, mono);
}

const lv_image_dsc_t *ui_icon7_status_image_for(const char *pack, uint16_t icon, unsigned size,
        bool *mono) {
	return icon7_pack_icon(ICON7_STATUS, pack, icon, size, mono);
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
		*mono = a.mono;
	return true;
}

const lv_image_dsc_t *ui_icon_pack_image(const char *id, bool compact) {
	return ui_icon_pack_image_for("inherit", id, compact);
}
