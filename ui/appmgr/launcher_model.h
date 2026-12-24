/* SPDX-License-Identifier: MIT */
#pragma once
#include <stddef.h>
#include <stdint.h>

enum launcher_kind { LAUNCH_APP, LAUNCH_FOLDER, LAUNCH_LINK, LAUNCH_ACTION, LAUNCH_COLLECTION };
enum launcher_folder { LAUNCH_ROOT, LAUNCH_ORGANIZER, LAUNCH_GAMES, LAUNCH_EXTRAS,
	LAUNCH_INSTALLED, LAUNCH_QUICK, LAUNCH_FOLDER_COUNT };
enum launcher_view { LAUNCH_CLASSIC, LAUNCH_SYMBIAN, LAUNCH_HERO, LAUNCH_LIST,
	LAUNCH_LEGACY_GRID, LAUNCH_LEGACY_LIST, LAUNCH_VIEW_COUNT };
enum { LAUNCH_SLOTS = 12, LAUNCH_NO_ART = 255 };

struct launcher_node {
	const char *id, *title, *target, *route;
	uint8_t kind;
	unsigned folder;
	uint8_t art;
	uint16_t icon;
};

const struct launcher_node *launcher_factory(unsigned folder, size_t *count);
const char *launcher_folder_title(unsigned folder);
int launcher_key_slot(uint16_t code);
const char *launcher_slot_key(unsigned slot);
