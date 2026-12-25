/* SPDX-License-Identifier: MIT */
#include "launcher_model.h"
#include <fw89/app.h>
#include <fw89/icons.h>

#define APP(id) {id, NULL, id, NULL, LAUNCH_APP, 0, LAUNCH_NO_ART, FW89_ICON_NONE}
#define FOLDER(id, title, child) {id, title, NULL, NULL, LAUNCH_FOLDER, child, LAUNCH_NO_ART, FW89_ICON_FOLDER_SIMPLE}
#define LINK(id, title, app, page, icon) {id, title, app, page, LAUNCH_LINK, LAUNCH_ROOT, LAUNCH_NO_ART, icon}

/* EL89's application set is smaller than the old Nokia one. The root keeps the 7cmOS
   folders and the three old package apps; the leaves follow what this firmware ships. */
static const struct launcher_node root[] = {
        APP("apps"),
        APP("messages"),
        APP("browser"),
        APP("camera"),
        APP("music"),
        APP("files"),
        {"organizer", "launcher.organizer", NULL, NULL, LAUNCH_FOLDER, LAUNCH_ORGANIZER,
                LAUNCH_NO_ART, FW89_ICON_CALENDAR_BLANK},
        {"games", "launcher.games", NULL, NULL, LAUNCH_FOLDER, LAUNCH_GAMES, LAUNCH_NO_ART,
                FW89_ICON_SQUARES_FOUR},
        {"extras", "launcher.extras", NULL, NULL, LAUNCH_FOLDER, LAUNCH_EXTRAS, LAUNCH_NO_ART,
                FW89_ICON_FOLDER_SIMPLE},
        APP("settings"),
        APP("gallery"),
        APP("calculator"),
};

static const struct launcher_node organizer[] = {
        APP("calendar"), APP("notes"), APP("world_time"), APP("date_calc"),
};
static const struct launcher_node games[] = {
        APP("music"), APP("pictures"), APP("gallery"), APP("j2me"),
        LINK("video", "video.name", "camera", "video", FW89_ICON_PLAY),
        LINK("manage-games", "launcher.manage_games", "apps", "manage", FW89_ICON_GEAR_SIX),
};
static const struct launcher_node extras[] = {
        APP("market"),
        APP("simmenu"),
        FOLDER("installed", "launcher.installed", LAUNCH_INSTALLED),
        APP("calculator"), APP("converter"), APP("stopwatch"), APP("countdown"), APP("date_calc"),
        APP("developer"), APP("terminal"), APP("viewer"), APP("documents"), APP("cellmon"),
        APP("speeddial"),
        FOLDER("quick", "launcher.quick", LAUNCH_QUICK),
        LINK("appearance", "settings.display", "settings", "display", FW89_ICON_SUN),
        APP("about"),
};
static const struct launcher_node installed[] = {
        LINK("app-manager", "launcher.manage_apps", "apps", "manage", FW89_ICON_GEAR_SIX),
        APP("j2me"), APP("gallery"), APP("viewer"), APP("documents"),
};
static const struct launcher_node quick[] = {
        APP("music"),
        {"play-pause", "launcher.toggle", NULL, NULL, LAUNCH_ACTION, 0, LAUNCH_NO_ART, FW89_ICON_PLAY},
        LINK("bluetooth", "settings.bluetooth", "settings", "bluetooth", FW89_ICON_BLUETOOTH),
        APP("calculator"),
};

#define TABLE(a) {a, sizeof(a) / sizeof(*a)}
static const struct {
	const struct launcher_node *nodes;
	size_t count;
} factory[] = {TABLE(root), TABLE(organizer), TABLE(games), TABLE(extras), TABLE(installed), TABLE(quick)};

const struct launcher_node *launcher_factory(unsigned folder, size_t *count) {
	if (folder >= LAUNCH_FOLDER_COUNT) {
		*count = 0;
		return NULL;
	}
	*count = factory[folder].count;
	return factory[folder].nodes;
}

const char *launcher_folder_title(unsigned folder) {
	static const char *const titles[] = {"ui.menu", "launcher.organizer", "launcher.games",
	        "launcher.extras", "launcher.installed", "launcher.quick"};
	return folder < LAUNCH_FOLDER_COUNT ? titles[folder] : "ui.menu";
}

static const uint16_t key_codes[] = {
        FW89_KC_NUM1, FW89_KC_NUM2, FW89_KC_NUM3, FW89_KC_NUM4, FW89_KC_NUM5, FW89_KC_NUM6,
        FW89_KC_NUM7, FW89_KC_NUM8, FW89_KC_NUM9, FW89_KC_STAR, FW89_KC_NUM0, FW89_KC_HASH};

int launcher_key_slot(uint16_t code) {
	for (unsigned i = 0; i < LAUNCH_SLOTS; i++)
		if (key_codes[i] == code)
			return i;
	return -1;
}

const char *launcher_slot_key(unsigned slot) {
	static const char *const labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"};
	return slot < LAUNCH_SLOTS ? labels[slot] : "";
}
