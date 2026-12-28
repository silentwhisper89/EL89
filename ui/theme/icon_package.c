/* SPDX-License-Identifier: MIT */
/*
 * The icons package's library tells the UI when its files are readable. The loader scans
 * /app/share/icons for the package's packs and /data/Icons7 for installed ones; the store pin
 * makes a package write reload them and rebuild the screens when it is done.
 */
#include <errno.h>
#include <stdatomic.h>
#include <unistd.h>

#include "ui/core.h"
#include "ui/icon7.h"
#include "ui/port.h"

#ifdef FW89_ICONS_PACKAGE
#include <fw89/system/store.h>

#ifndef ICONS_ROM_DIR
#define ICONS_ROM_DIR "/app/share/icons"
#endif

static atomic_bool changed;

static void package_changed(bool open) {
	(void)open;
	atomic_store(&changed, true);
	ui_port_wake();
}

void ui_icons_start(void) {
	static const char *const names[] = {"fw89_icons"};
	static void *addrs[1];
	static const struct fw89_store_pin pin = {
	        .library = "icons",
	        .names = names,
	        .count = 1,
	        .addrs = addrs,
	        .changed = package_changed,
	};
	(void)fw89_store_pin(&pin);
	atomic_store(&changed, false);
	icon7_reload();
}

static void look_again(lv_timer_t *t) {
	lv_timer_delete(t);
	atomic_store(&changed, true);
	ui_port_wake();
}

void ui_icons_follow(void) {
	if (!atomic_exchange(&changed, false))
		return;
	if (access(ICONS_ROM_DIR, R_OK) < 0 && errno == EBUSY) {
		lv_timer_create(look_again, 50, NULL);
		return;
	}
	icon7_forget_all_images();
	icon7_reload();
	ui_rebuild_all();
}
#else
void ui_icons_start(void) {
	icon7_reload();
}

void ui_icons_follow(void) {
}
#endif
