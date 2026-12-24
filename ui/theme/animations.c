/* SPDX-License-Identifier: MIT */
/*
 * Global UI animations switch. The old 7cmOS configuration had one switch for boot, charging,
 * marquee, cursor and other motion; this persists it in its own settings namespace. The test
 * harness's noanim flag still wins, so the host tests keep their deterministic frames.
 */
#include <errno.h>

#include <fw89/settings.h>
#include <fw89/theme.h>

#include "ui/core.h"

static bool enabled = true;

static const struct fw89_setting anim_keys[] = {
        {1, FW89_SETTING_BOOL, "on", 0, 1, 1, NULL},
};
static const struct fw89_settings_def anim_def = {
        .name = "ui-animation", .version = 1, .keys = anim_keys, .count = 1};

void ui_animations_restore(void) {
	enabled = true;
	fw89_settings *st = fw89_settings_open(&anim_def);
	if (!st)
		return;
	enabled = fw89_settings_get_bool(st, 1);
	fw89_settings_close(st);
}

bool ui_animations_on(void) {
	return !ui_test.noanim && enabled;
}

bool fw89_animations_enabled(void) {
	return enabled;
}

int fw89_animations_set(bool on) {
	enabled = on;
	int rc = 0;
	fw89_settings *st = fw89_settings_open(&anim_def);
	if (!st)
		rc = -errno ? -errno : -EIO;
	else {
		rc = fw89_settings_set_bool(st, 1, on);
		fw89_settings_close(st);
	}
	ui_rebuild_all();
	return rc;
}
