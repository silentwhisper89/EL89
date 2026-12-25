/* SPDX-License-Identifier: MIT */
/*
 * Reading .7cicons files without the rest of FW89's icon-pack subsystem.
 * The format is 7cmOS's (doc/ui/icon-packs.md): a ZIP file with manifest.json and square PNGs.
 * The file is opened for each picture only, so that a pack in use keeps no volume busy.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define FW89_ICON_PACK_ID_MAX 64
#define FW89_ICON_PACK_MAX    32
#define UI_PACK_FILE_MAX   (16u * 1024 * 1024)
#define UI_PACK_FRAMES_MAX 12

enum icon7_group {
	ICON7_APPS,
	ICON7_SYSTEM,
	ICON7_STATUS,
	ICON7_GROUPS
};

struct fw89_icon_pack_info {
	char id[FW89_ICON_PACK_ID_MAX];
	char name[96], version[32], author[96], licence[64];
	char fallback[FW89_ICON_PACK_ID_MAX];
	enum icon7_group group;
	unsigned images, animations;
};

struct ui_pack_item {
	uint16_t key;
	uint8_t size;
	uint8_t frame;       /* 0 for the still picture, else from 1 */
	uint8_t fps, frames; /* of a frame's animation */
	uint8_t method;
	uint32_t offset, packed, length, crc;
};

struct ui_pack {
	struct fw89_icon_pack_info info;
	bool mono;
	char *path;
	int fd;
	char *keys;
	struct ui_pack_item *items;
	unsigned n;
};

/* Checks the file and its manifest, not the pictures: 0, or an error. */
int ui_pack_open(const char *path, struct ui_pack **out);
void ui_pack_close(struct ui_pack *p);
/* Keeps the file open until ui_pack_close(), for reading many pictures. */
int ui_pack_hold(struct ui_pack *p);

/* The bytes of a picture: alpha for a mono pack, else RGB565 and then alpha. */
size_t ui_pack_bytes(const struct ui_pack *p, const struct ui_pack_item *it);
int ui_pack_pixels(const struct ui_pack *p, const struct ui_pack_item *it, uint8_t *out);

/* The largest still picture of the key, or of its other name, up to max pixels; or NULL. */
const struct ui_pack_item *ui_pack_find(const struct ui_pack *p, const char *key, unsigned max);
/* The first frame of the largest animation up to max; its others follow it. */
const struct ui_pack_item *ui_pack_find_frames(
        const struct ui_pack *p, const char *key, unsigned max);

/* Whether id is one of 7cmOS's own packs, which a file may fall back on. */
bool ui_pack_builtin(const char *id);
