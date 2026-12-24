/* SPDX-License-Identifier: MIT */
/*
 * Settings (doc/ui/README.md, "Settings"): sound, display, date and time (datetime.c), language,
 * keypad lock, storage, reset, About and Bluetooth. Bluetooth reflects the live controller.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <fw89/bluetooth.h>
#include <fw89/system/store.h>
#include <fw89/t9.h>

#include "settings.h"

/* --- Values --------------------------------------------------------------------------------- */

#define SYS_COUNT (FW89_SYS_T9_NEXT + 1)

/* The running clock's caps (D65), fastest first. */
#if defined(FW89_SGOLD_FULL)
/* SGOLD: the stock's 104, 52 and 26 MHz and the AHB's 208 (platform/cpu.h). */
#define CPU_DEFAULT_MHZ 104
static const int16_t cpu_caps[] = {208, CPU_DEFAULT_MHZ, 52, 26};
#else
#define CPU_DEFAULT_MHZ 208
static const int16_t cpu_caps[] = {CPU_DEFAULT_MHZ, 104, 52};
#endif
#define N_CPU_CAPS (sizeof(cpu_caps) / sizeof(cpu_caps[0]))

static int32_t vals[SYS_COUNT] = {
        [FW89_SYS_LANGUAGE] = 0,
        [FW89_SYS_CLOCK_24H] = 1,
        [FW89_SYS_TIMEZONE_MIN] = 0,
        [FW89_SYS_VOLUME] = 9,
        [FW89_SYS_KEY_TONES] = 8,
        [FW89_SYS_EQ] = FW89_EQ_FLAT,
        [FW89_SYS_PAUSE_ON_UNPLUG] = 1,
        [FW89_SYS_BRIGHTNESS] = 5,
        [FW89_SYS_BACKLIGHT_S] = 30,
        [FW89_SYS_AUTOLOCK_S] = 0,
        [FW89_SYS_LEGACY_CP1251] = 0,
        [FW89_SYS_KEY_CLICKS] = 0,
        [FW89_SYS_SLIDER_LOCK] = 1,
        [FW89_SYS_CPU_WIDGET] = 0,
        [FW89_SYS_CPU_MAX_MHZ] = CPU_DEFAULT_MHZ,
        [FW89_SYS_RAM_WIDGET] = 0,
};
static bool setting; /* inside st_set: its own FW89_EV_SETTING needs no reading back */

/* A theme pack has one fixed image set, so it has one style to list. Standalone .7cscheme
   files may still carry both Dark and Light variants. */
#define THEME_SCHEME_CACHE 64
static bool theme_pack_cache[THEME_SCHEME_CACHE];
static unsigned theme_pack_cache_count;

static bool theme_scheme_is_pack(unsigned scheme) {
	const char *id = fw89_theme_scheme_id(scheme);
	if (!id || strncmp(id, "user.", 5))
		return false;
	char path[128];
	if (snprintf(path, sizeof(path), "/data/Themes/%s/theme.7cscheme", id) < (int)sizeof(path) &&
	        access(path, F_OK) == 0)
		return true;
	if (snprintf(path, sizeof(path), "/card/Themes/%s/theme.7cscheme", id) < (int)sizeof(path) &&
	        access(path, F_OK) == 0)
		return true;
	return false;
}

static void theme_pack_cache_refresh(void) {
	unsigned n = fw89_theme_scheme_count();
	theme_pack_cache_count = n < THEME_SCHEME_CACHE ? n : THEME_SCHEME_CACHE;
	for (unsigned i = 0; i < theme_pack_cache_count; i++)
		theme_pack_cache[i] = theme_scheme_is_pack(i);
}

static bool theme_scheme_is_pack_cached(unsigned scheme) {
	return scheme < theme_pack_cache_count ? theme_pack_cache[scheme]
	                                       : theme_scheme_is_pack(scheme);
}

static unsigned theme_scheme_rows(unsigned scheme) {
	return theme_scheme_is_pack_cached(scheme) ? 1u : 2u;
}

static unsigned theme_row_count(void) {
	unsigned n = fw89_theme_scheme_count(), rows = 0;
	for (unsigned i = 0; i < n; i++)
		rows += theme_scheme_rows(i);
	return rows;
}

static bool theme_row_scheme(unsigned row, unsigned *scheme, bool *light) {
	unsigned n = fw89_theme_scheme_count();
	for (unsigned i = 0; i < n; i++) {
		unsigned rows = theme_scheme_rows(i);
		if (row < rows) {
			*scheme = i;
			*light = rows == 2 && row == 1;
			return true;
		}
		row -= rows;
	}
	return false;
}

static unsigned theme_focus_row(unsigned scheme, bool light) {
	unsigned n = fw89_theme_scheme_count(), row = 0;
	if (scheme >= n)
		return 0;
	for (unsigned i = 0; i < scheme; i++)
		row += theme_scheme_rows(i);
	return row + (theme_scheme_is_pack_cached(scheme) ? 0u : (light ? 1u : 0u));
}

static void load(int id) {
	int32_t v;
	if (fw89_sys_get(id, &v) == 0)
		vals[id] = v;
}

int32_t st_get(int id) {
	return id > 0 && id < SYS_COUNT ? vals[id] : 0;
}

int st_set(int id, int32_t value) {
	setting = true;
	int ret = fw89_sys_set(id, value);
	setting = false;
	if (!ret)
		vals[id] = value;
	else {
		load(id);
		if (id != FW89_SYS_CPU_MAX_MHZ && id < FW89_SYS_T9)
			fw89_error(fw89_tr("settings.save_failed"));
	}
	return ret;
}

static void on_event(const struct fw89_event *ev, void *ctx) {
	(void)ctx;
	if (ev->type == FW89_EV_SETTING && !setting && ev->u.setting.id < SYS_COUNT)
		load(ev->u.setting.id);
}

/* --- Text ----------------------------------------------------------------------------------- */

const char *st_subst(char *buf, size_t len, const char *key, const char *v) {
	const char *t = fw89_tr(key), *at = strstr(t, "{v}");
	if (!at)
		snprintf(buf, len, "%s", t);
	else
		snprintf(buf, len, "%.*s%s%s", (int)(at - t), t, v, at + 3);
	return buf;
}

const char *st_duration(char *buf, size_t len, int32_t seconds) {
	char n[12];
	bool min = seconds >= 60 && seconds % 60 == 0;
	snprintf(n, sizeof(n), "%ld", (long)(min ? seconds / 60 : seconds));
	return st_subst(buf, len, min ? "settings.min" : "settings.sec", n);
}

const char *st_size(char *buf, size_t len, uint64_t bytes) {
	unsigned unit = 0;
	uint64_t scale = 1;
	while (unit < 3 && bytes >= scale * 1024) {
		scale *= 1024;
		unit++;
	}
	char ukey[32];
	snprintf(ukey, sizeof(ukey), "settings.units.%u", unit);
	uint64_t tenths = (bytes * 10 + scale / 2) / scale;
	if (unit == 0 || tenths >= 1000)
		snprintf(buf, len, "%llu %s", (unsigned long long)((tenths + 5) / 10), fw89_tr(ukey));
	else
		snprintf(buf, len, "%llu%s%llu %s", (unsigned long long)(tenths / 10),
		        fw89_tr("settings.decimal"), (unsigned long long)(tenths % 10), fw89_tr(ukey));
	return buf;
}

bool st_space(const char *dir, uint64_t *avail, uint64_t *total) {
	return fw89_fs_space(dir, avail, total, NULL);
}

const char *st_free_text(char *buf, size_t len, const char *dir) {
	uint64_t avail, total;
	struct fw89_status st;
	fw89_status_get(&st);
	bool card = !strcmp(dir, FW89_DIR_CARD);
	if ((card && st.card != FW89_CARD_MOUNTED) || !st_space(dir, &avail, &total)) {
		snprintf(buf, len, "%s", fw89_tr(card ? "settings.no_card" : "settings.unknown"));
		return buf;
	}
	char size[24];
	return st_subst(buf, len, "settings.free", st_size(size, sizeof(size), avail));
}

static void slider(struct fw89_row *r, const char *key, int32_t level, int max, char *buf) {
	snprintf(buf, 12, "%ld", (long)level);
	r->kind = FW89_ROW_SLIDER;
	r->label = fw89_tr(key);
	r->value = buf;
	r->level = (uint8_t)level;
	r->max = (uint8_t)max;
}

static void radio(struct fw89_row *r, const char *label, bool on) {
	r->label = label;
	r->tail = FW89_TAIL_RADIO;
	r->on = on;
}

static void toggle(struct fw89_row *r, const char *key, bool on) {
	r->label = fw89_tr(key);
	r->tail = FW89_TAIL_TOGGLE;
	r->on = on;
}

static bool left_right(const struct fw89_key *k) {
	return (k->type == FW89_KEY_PRESS || k->type == FW89_KEY_REPEAT) &&
	       (k->role == FW89_ROLE_LEFT || k->role == FW89_ROLE_RIGHT);
}

/* Left/Right on a slider row: one step within min..max. */
static void step(fw89_screen *s, int id, int min, int max, const struct fw89_key *k) {
	int32_t v = st_get(id) + (k->role == FW89_ROLE_RIGHT ? 1 : -1);
	if (v < min || v > max)
		return;
	st_set(id, v);
	fw89_list_set_focus(s, fw89_list_focus(s));
}

static void back_softkeys(fw89_screen *s, bool centre) {
	fw89_softkeys(s, NULL, centre ? FW89_ICON_CHECK : FW89_ICON_NONE, fw89_tr("ui.back"));
}

/* --- Sound ---------------------------------------------------------------------------------- */

enum {
	S_MEDIA,
	S_TONES,
	S_CLICKS,
	S_EQ,
	S_UNPLUG,
	S_COUNT
};

static const struct fw89_screen_def eq_def;

static const char *eq_name(int eq) {
	static char key[32];
	snprintf(key, sizeof(key), "music.eq_names.%d", eq);
	return fw89_tr(key);
}

static void sound_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char v[2][12];
	switch (i) {
		case S_MEDIA:
			slider(r, "settings.media", st_get(FW89_SYS_VOLUME), FW89_VOLUME_MAX, v[0]);
			break;
		case S_TONES:
			slider(r, "settings.tones", st_get(FW89_SYS_KEY_TONES), FW89_VOLUME_MAX, v[1]);
			break;
		case S_CLICKS:
			toggle(r, "settings.key_clicks", st_get(FW89_SYS_KEY_CLICKS));
			break;
		case S_EQ:
			r->kind = FW89_ROW_DOUBLE;
			r->icon = FW89_ICON_EQUALIZER;
			r->label = fw89_tr("settings.equalizer");
			r->sub = eq_name(st_get(FW89_SYS_EQ));
			r->tail = FW89_TAIL_NEXT;
			break;
		default:
			toggle(r, "settings.pause_unplug", st_get(FW89_SYS_PAUSE_ON_UNPLUG));
			break;
	}
}

static void sound_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.sound"));
	fw89_list(s, S_COUNT, -1, sound_row, 0);
	back_softkeys(s, true);
}

static bool sound_key(fw89_screen *s, const struct fw89_key *k) {
	unsigned f = fw89_list_focus(s);
	if (!left_right(k) || f > S_TONES)
		return false;
	step(s, f == S_MEDIA ? FW89_SYS_VOLUME : FW89_SYS_KEY_TONES, 0, FW89_VOLUME_MAX, k);
	if (f == S_TONES)
		fw89_audio_beep(FW89_BEEP_KEY);
	return true;
}

static void sound_activate(fw89_screen *s, unsigned row) {
	if (row == S_CLICKS)
		st_set(FW89_SYS_KEY_CLICKS, !st_get(FW89_SYS_KEY_CLICKS));
	else if (row == S_UNPLUG)
		st_set(FW89_SYS_PAUSE_ON_UNPLUG, !st_get(FW89_SYS_PAUSE_ON_UNPLUG));
	else if (row == S_EQ) {
		fw89_screen_push(fw89_screen_app(s), &eq_def, NULL);
		return;
	}
	fw89_list_set_focus(s, row);
}

static const struct fw89_screen_def sound_def = {
        .id = "sound", .build = sound_build, .key = sound_key, .activate = sound_activate};

/* The presets; the custom curve isn't settable through the SDK. */
static const uint8_t eqs[] = {FW89_EQ_FLAT, FW89_EQ_BASS, FW89_EQ_TREBLE, FW89_EQ_VOCAL,
        FW89_EQ_ROCK, FW89_EQ_POP, FW89_EQ_JAZZ, FW89_EQ_CLASSICAL};
#define N_EQS (sizeof(eqs) / sizeof(eqs[0]))

static void eq_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	radio(r, eq_name(eqs[i]), st_get(FW89_SYS_EQ) == eqs[i]);
}

static void eq_build(fw89_screen *s) {
	unsigned focus = 0;
	for (unsigned i = 0; i < N_EQS; i++)
		if (eqs[i] == st_get(FW89_SYS_EQ))
			focus = i;
	fw89_title(s, fw89_tr("settings.equalizer"));
	fw89_list(s, N_EQS, FW89_ROW_SINGLE, eq_row, focus);
	back_softkeys(s, true);
}

static void eq_activate(fw89_screen *s, unsigned row) {
	if (st_set(FW89_SYS_EQ, eqs[row])) {
		fw89_screen_rebuild(s);
		return;
	}
	fw89_list_set_focus(s, row);
}

static const struct fw89_screen_def eq_def = {
        .id = "equalizer", .build = eq_build, .activate = eq_activate};

/* --- Display -------------------------------------------------------------------------------- */

enum {
	D_BRIGHTNESS,
	D_THEME,
	D_FONT,
	D_ICONS,
	D_STYLE,
	D_STATUSBAR,
	D_BACKLIGHT,
	D_WALLPAPER,
	D_CPU,
	D_RAM,
	D_COUNT
};

/* The S66 cable image has one backlight setting and a fixed key idle
 * timer. Keep the software-only display options, in their usual order. */
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
#define D_FIRST D_WALLPAPER
#else
#define D_FIRST D_BRIGHTNESS
#endif

#define BRIGHTNESS_MAX 5

static const struct fw89_screen_def backlight_def;

static void display_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char v[12], sub[16];
	i += D_FIRST;
	if (i == D_BRIGHTNESS) {
		slider(r, "settings.brightness", st_get(FW89_SYS_BRIGHTNESS), BRIGHTNESS_MAX, v);
		return;
	}
	if (i == D_THEME) {
		static char theme_sub[64];
		bool light = false;
		unsigned scheme = fw89_theme_selected(&light);
		const char *name = fw89_theme_scheme_name(scheme);
		if (theme_scheme_is_pack(scheme))
			snprintf(theme_sub, sizeof(theme_sub), "%s", name ? name : "");
		else
			snprintf(theme_sub, sizeof(theme_sub), "%s · %s", name ? name : "",
			        fw89_tr(light ? "settings.theme_light" : "settings.theme_dark"));
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_CIRCLE;
		r->label = fw89_tr("settings.theme");
		r->sub = theme_sub;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == D_FONT) {
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_FILE_TEXT;
		r->label = fw89_tr("settings.typography");
		r->sub = fw89_font_name(fw89_font_selected());
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == D_ICONS) {
		static char icon_sub[96];
		struct fw89_icon_theme info;
		icon_sub[0] = 0;
		for (unsigned n = 0; n < fw89_icon_theme_count(FW89_APP_ICONS); n++)
			if (fw89_icon_theme_at(FW89_APP_ICONS, n, &info) && info.active) {
				snprintf(icon_sub, sizeof(icon_sub), "%s", info.name);
				break;
			}
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_SQUARES_FOUR;
		r->label = fw89_tr("settings.icons");
		r->sub = icon_sub;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == D_STYLE) {
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_GEAR_SIX;
		r->label = fw89_tr("settings.style");
		r->sub = fw89_tr(fw89_style_relief() ? "settings.style_gloss" : "settings.style_flat");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == D_STATUSBAR) {
		static char status_sub[96];
		unsigned pack = fw89_statusbar_icon_selected();
		struct fw89_icon_theme info;
		status_sub[0] = 0;
		if (fw89_icon_theme_at(FW89_STATUS_ICONS, pack, &info))
			snprintf(status_sub, sizeof(status_sub), "%s", info.name);
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_DEVICE_MOBILE;
		r->label = fw89_tr("settings.statusbar");
		r->sub = status_sub;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == D_WALLPAPER) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_FILE_IMAGE;
		r->label = fw89_tr("settings.wallpaper_reset");
		return;
	}
	if (i == D_RAM) {
		toggle(r, "settings.ram_widget", st_get(FW89_SYS_RAM_WIDGET));
		return;
	}
	if (i == D_CPU) {
		toggle(r, "settings.cpu_widget", st_get(FW89_SYS_CPU_WIDGET));
		return;
	}
	r->kind = FW89_ROW_DOUBLE;
	r->icon = FW89_ICON_TIMER;
	r->label = fw89_tr("settings.backlight");
	r->sub = st_duration(sub, sizeof(sub), st_get(FW89_SYS_BACKLIGHT_S));
	r->tail = FW89_TAIL_NEXT;
}

static void display_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.display"));
	fw89_list(s, D_COUNT - D_FIRST, -1, display_row, 0);
	back_softkeys(s, false);
}

static bool display_key(fw89_screen *s, const struct fw89_key *k) {
	if (!left_right(k) || fw89_list_focus(s) + D_FIRST != D_BRIGHTNESS)
		return false;
	step(s, FW89_SYS_BRIGHTNESS, 1, BRIGHTNESS_MAX, k);
	return true;
}

static bool theme_import_done(fw89_screen *s, const char *path, void *ctx) {
	(void)s;
	int rc = fw89_theme_import(path);
	if (rc) {
		fw89_toast(fw89_tr("settings.theme_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(fw89_tr("settings.theme_imported"), FW89_ICON_CHECK_CIRCLE);
	if (ctx)
		fw89_screen_rebuild(ctx);
	return true;
}

static bool theme_pack_card;
static int theme_delete_pending = -1;
static unsigned theme_delete_count;
static const char *theme_delete_choices[32];

static const char *theme_user_label(unsigned index) {
	unsigned total = fw89_theme_scheme_count();
	unsigned users = fw89_theme_user_count();
	if (index >= users || total < users)
		return "";
	unsigned scheme = total - users + index;
	const char *name = fw89_theme_scheme_name(scheme);
	if (name && name[0])
		return name;
	const char *id = fw89_theme_scheme_id(scheme);
	return id ? id : "";
}

static bool theme_pack_done(fw89_screen *s, const char *path, void *ctx) {
	(void)s;
	if (fw89_theme_pack_install_to(path, theme_pack_card)) {
		fw89_toast(fw89_tr("settings.theme_pack_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(fw89_tr("settings.theme_pack_installed"), FW89_ICON_CHECK_CIRCLE);
	if (ctx)
		fw89_screen_rebuild(ctx);
	return true;
}

static void theme_pack_pick(fw89_screen *s, bool card) {
	theme_pack_card = card;
	struct fw89_folder_pick pick = {
	        .title = fw89_tr("settings.theme_pack_install"),
	        .start = "/card",
	        .done = theme_pack_done,
	};
	fw89_file_pick(fw89_screen_app(s), &pick, s);
}

static void theme_target_chosen(fw89_screen *s, int index) {
	if (index < 0)
		return;
	theme_pack_pick(s, index != 0);
}

static void theme_pack_start(fw89_screen *s) {
	struct fw89_status st;
	fw89_status_get(&st);
	if (st.card != FW89_CARD_MOUNTED) {
		theme_pack_pick(s, false);
		return;
	}
	const char *items[] = {
	        fw89_tr("settings.theme_target_phone"),
	        fw89_tr("settings.theme_target_card"),
	};
	fw89_sheet(s, fw89_tr("settings.theme_pack_install"), items, 2, 1, theme_target_chosen);
}

static void theme_delete_confirmed(fw89_screen *s, bool left) {
	if (!left || theme_delete_pending < 0) {
		theme_delete_pending = -1;
		return;
	}
	int rc = fw89_theme_user_delete((unsigned)theme_delete_pending);
	theme_delete_pending = -1;
	if (rc)
		fw89_toast(fw89_tr("settings.theme_delete_bad"), FW89_ICON_WARNING);
	else
		fw89_toast(fw89_tr("settings.theme_deleted"), FW89_ICON_CHECK_CIRCLE);
	fw89_screen_rebuild(s);
}

static void theme_delete_chosen(fw89_screen *s, int index) {
	if (index < 0 || (unsigned)index >= theme_delete_count)
		return;
	theme_delete_pending = index;
	struct fw89_dialog d = {
	        .icon = FW89_ICON_TRASH,
	        .tone = FW89_TONE_DANGER,
	        .title = fw89_tr("settings.theme_delete"),
	        .name = theme_user_label((unsigned)index),
	        .text = fw89_tr("settings.theme_delete_text"),
	        .left = fw89_tr("settings.theme_delete_action"),
	        .right = fw89_tr("ui.cancel"),
	        .done = theme_delete_confirmed,
	};
	fw89_dialog_show(s, &d);
}

static void theme_delete_start(fw89_screen *s) {
	unsigned n = fw89_theme_user_count();
	if (!n) {
		fw89_toast(fw89_tr("settings.theme_delete_none"), FW89_ICON_INFO);
		return;
	}
	if (n > 32)
		n = 32;
	theme_delete_count = n;
	for (unsigned i = 0; i < n; i++)
		theme_delete_choices[i] = theme_user_label(i);
	fw89_sheet(s, fw89_tr("settings.theme_delete"), theme_delete_choices, n, 0,
	        theme_delete_chosen);
}

static void theme_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	unsigned n = theme_row_count();
	if (i == n) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_FILE;
		r->label = fw89_tr("settings.theme_import");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == n + 1) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_FILE;
		r->label = fw89_tr("settings.theme_pack_install");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (i == n + 2) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_TRASH;
		r->label = fw89_tr("settings.theme_delete");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	unsigned scheme;
	bool light;
	if (!theme_row_scheme(i, &scheme, &light))
		return;
	r->label = fw89_theme_scheme_name(scheme);
	if (theme_scheme_is_pack_cached(scheme)) {
		r->kind = FW89_ROW_SINGLE;
		r->sub = NULL;
		return;
	}
	r->kind = FW89_ROW_DOUBLE;
	r->sub = fw89_tr(light ? "settings.theme_light" : "settings.theme_dark");
}

static void theme_activate(fw89_screen *s, unsigned row) {
	unsigned n = theme_row_count();
	if (row == n) {
		struct fw89_folder_pick pick = {
		        .title = fw89_tr("settings.theme_import"),
		        .start = "/card",
		        .done = theme_import_done,
		};
		fw89_file_pick(fw89_screen_app(s), &pick, s);
		return;
	}
	if (row == n + 1) {
		theme_pack_start(s);
		return;
	}
	if (row == n + 2) {
		theme_delete_start(s);
		return;
	}
	unsigned scheme;
	bool light;
	if (!theme_row_scheme(row, &scheme, &light))
		return;
	int rc = fw89_theme_apply(scheme, light);
	if (rc)
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void theme_build(fw89_screen *s) {
	bool light = false;
	unsigned scheme = fw89_theme_selected(&light);
	theme_pack_cache_refresh();
	unsigned n = theme_row_count();
	fw89_title(s, fw89_tr("settings.theme"));
	fw89_list(s, n + 3, -1, theme_row, theme_focus_row(scheme, light));
	back_softkeys(s, false);
}

static const struct fw89_screen_def theme_def = {
        .id = "theme", .build = theme_build, .activate = theme_activate};

static bool font_install_done(fw89_screen *s, const char *path, void *ctx) {
	(void)s;
	if (fw89_font_pack_install(path)) {
		fw89_toast(fw89_tr("settings.font_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(fw89_tr("settings.font_installed"), FW89_ICON_CHECK_CIRCLE);
	if (ctx)
		fw89_screen_rebuild(ctx);
	return true;
}

static void font_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	if (i == FW89_FONT_COUNT) {
		static char count[16];
		unsigned have = 0;
		for (unsigned f = 1; f < FW89_FONT_COUNT; f++)
			if (fw89_font_available(f))
				have++;
		snprintf(count, sizeof(count), "%u/%u", have, (unsigned)(FW89_FONT_COUNT - 1));
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_FILE;
		r->label = fw89_tr("settings.font_install");
		r->sub = count;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	radio(r, fw89_font_name(i), i == fw89_font_selected());
}

static void font_activate(fw89_screen *s, unsigned row) {
	if (row == FW89_FONT_COUNT) {
		struct fw89_folder_pick pick = {
		        .title = fw89_tr("settings.font_install"),
		        .start = "/card",
		        .done = font_install_done,
		};
		fw89_file_pick(fw89_screen_app(s), &pick, s);
		return;
	}
	if (fw89_font_set(row))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void font_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.font"));
	fw89_list(s, FW89_FONT_COUNT + 1, -1, font_row, fw89_font_selected());
	back_softkeys(s, false);
}

static const struct fw89_screen_def font_def = {
        .id = "font", .build = font_build, .activate = font_activate};

enum {
	TYP_FONT,
	TYP_TEXT_SIZE,
	TYP_TITLE_FONT,
	TYP_CLOCK_FONT,
	TYP_ANIMATIONS,
	TYP_SMOOTHING,
	TYP_HINTING,
	TYP_COUNT
};

static const char *const typ_size_keys[] = {
        "settings.size_small", "settings.size_normal", "settings.size_large"};
static const char *const typ_smooth_keys[] = {"settings.smooth_gray", "settings.smooth_mono"};
static const char *const typ_hint_keys[] = {
        "settings.hint_off", "settings.hint_light", "settings.hint_normal", "settings.hint_full"};
static const char *typ_size_choices[3];
static const char *typ_smooth_choices[2];
static const char *typ_hint_choices[4];
static const char *typ_family_choices[FW89_FONT_COUNT];

static void typ_families_fill(void) {
	typ_family_choices[0] = fw89_tr("settings.inherit_font");
	for (unsigned i = 1; i < FW89_FONT_COUNT; i++)
		typ_family_choices[i] = fw89_font_name(i);
}

static void typ_size_chosen(fw89_screen *s, int index) {
	(void)s;
	if (index >= 0 && fw89_font_text_size_set((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void typ_title_chosen(fw89_screen *s, int index) {
	(void)s;
	if (index >= 0 && fw89_font_title_set((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void typ_clock_chosen(fw89_screen *s, int index) {
	(void)s;
	if (index >= 0 && fw89_font_clock_set((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void typ_smooth_chosen(fw89_screen *s, int index) {
	(void)s;
	if (index >= 0 && fw89_font_smoothing_set((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void typ_hint_chosen(fw89_screen *s, int index) {
	(void)s;
	if (index >= 0 && fw89_font_hinting_set((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void typography_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	r->kind = FW89_ROW_DOUBLE;
	r->tail = FW89_TAIL_NEXT;
	if (i == TYP_FONT) {
		r->icon = FW89_ICON_FILE_TEXT;
		r->label = fw89_tr("settings.font");
		r->sub = fw89_font_name(fw89_font_selected());
	} else if (i == TYP_TEXT_SIZE) {
		r->icon = FW89_ICON_FILE_TEXT;
		r->label = fw89_tr("settings.text_size");
		r->sub = fw89_tr(typ_size_keys[fw89_font_text_size() < 3 ? fw89_font_text_size() : 1]);
	} else if (i == TYP_TITLE_FONT) {
		unsigned family = fw89_font_title_selected();
		r->icon = FW89_ICON_LIST;
		r->label = fw89_tr("settings.font_title");
		r->sub = family ? fw89_font_name(family) : fw89_tr("settings.inherit_font");
	} else if (i == TYP_CLOCK_FONT) {
		unsigned family = fw89_font_clock_selected();
		r->icon = FW89_ICON_CLOCK;
		r->label = fw89_tr("settings.font_clock");
		r->sub = family ? fw89_font_name(family) : fw89_tr("settings.inherit_font");
	} else if (i == TYP_ANIMATIONS) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_PLAY;
		r->label = fw89_tr("settings.animations");
		r->tail = FW89_TAIL_TOGGLE;
		r->on = fw89_animations_enabled();
	} else if (i == TYP_SMOOTHING) {
		unsigned mode = fw89_font_smoothing_selected();
		r->icon = FW89_ICON_CIRCLE_NOTCH;
		r->label = fw89_tr("settings.smoothing");
		r->sub = fw89_tr(typ_smooth_keys[mode < 2 ? mode : 0]);
	} else if (i == TYP_HINTING) {
		unsigned level = fw89_font_hinting_selected();
		r->icon = FW89_ICON_EQUALIZER;
		r->label = fw89_tr("settings.hinting");
		r->sub = fw89_tr(typ_hint_keys[level < 4 ? level : 0]);
	}
}

static void typography_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.typography"));
	fw89_list(s, TYP_COUNT, -1, typography_row, 0);
	back_softkeys(s, false);
}

static void typography_activate(fw89_screen *s, unsigned row) {
	if (row == TYP_FONT) {
		fw89_screen_push(fw89_screen_app(s), &font_def, NULL);
	} else if (row == TYP_TEXT_SIZE) {
		for (unsigned i = 0; i < 3; i++)
			typ_size_choices[i] = fw89_tr(typ_size_keys[i]);
		fw89_sheet(s, fw89_tr("settings.text_size"), typ_size_choices, 3,
		        fw89_font_text_size() < 3 ? fw89_font_text_size() : 1, typ_size_chosen);
	} else if (row == TYP_TITLE_FONT) {
		typ_families_fill();
		unsigned family = fw89_font_title_selected();
		fw89_sheet(s, fw89_tr("settings.font_title"), typ_family_choices, FW89_FONT_COUNT,
		        family < FW89_FONT_COUNT ? family : 0, typ_title_chosen);
	} else if (row == TYP_CLOCK_FONT) {
		typ_families_fill();
		unsigned family = fw89_font_clock_selected();
		fw89_sheet(s, fw89_tr("settings.font_clock"), typ_family_choices, FW89_FONT_COUNT,
		        family < FW89_FONT_COUNT ? family : 0, typ_clock_chosen);
	} else if (row == TYP_ANIMATIONS) {
		if (fw89_animations_set(!fw89_animations_enabled()))
			fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
	} else if (row == TYP_SMOOTHING) {
		for (unsigned i = 0; i < 2; i++)
			typ_smooth_choices[i] = fw89_tr(typ_smooth_keys[i]);
		unsigned mode = fw89_font_smoothing_selected();
		fw89_sheet(s, fw89_tr("settings.smoothing"), typ_smooth_choices, 2,
		        mode < 2 ? mode : 0, typ_smooth_chosen);
	} else if (row == TYP_HINTING) {
		for (unsigned i = 0; i < 4; i++)
			typ_hint_choices[i] = fw89_tr(typ_hint_keys[i]);
		unsigned level = fw89_font_hinting_selected();
		fw89_sheet(s, fw89_tr("settings.hinting"), typ_hint_choices, 4,
		        level < 4 ? level : 0, typ_hint_chosen);
	}
}

static const struct fw89_screen_def typography_def = {
        .id = "typography", .build = typography_build, .activate = typography_activate};

static bool icons_import_done(fw89_screen *s, const char *path, void *ctx) {
	(void)ctx;
	if (fw89_icon_theme_install(FW89_APP_ICONS, path)) {
		fw89_toast(fw89_tr("settings.iconpack_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(fw89_tr("settings.iconpack_installed"), FW89_ICON_CHECK_CIRCLE);
	if (s)
		fw89_screen_rebuild(s);
	return true;
}

static void icons_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char names[40][96];
	struct fw89_icon_theme info;
	if (i >= fw89_icon_theme_count(FW89_APP_ICONS)) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_FILE;
		r->label = fw89_tr("settings.iconpack_install");
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	if (!fw89_icon_theme_at(FW89_APP_ICONS, i, &info)) {
		r->icon = FW89_ICON_NONE;
		return;
	}
	snprintf(names[i], sizeof(names[i]), "%s", info.name);
	radio(r, names[i], info.active);
}

static void icons_activate(fw89_screen *s, unsigned row) {
	unsigned count = fw89_icon_theme_count(FW89_APP_ICONS);
	struct fw89_icon_theme info;
	if (row >= count) {
		struct fw89_folder_pick pick = {
		        .title = fw89_tr("settings.iconpack_install"),
		        .start = "/card",
		        .done = icons_import_done,
		};
		fw89_file_pick(fw89_screen_app(s), &pick, s);
		return;
	}
	if (fw89_icon_theme_at(FW89_APP_ICONS, row, &info) &&
	        fw89_icon_theme_select(FW89_APP_ICONS, info.id))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void icons_build(fw89_screen *s) {
	struct fw89_icon_theme info;
	unsigned count = fw89_icon_theme_count(FW89_APP_ICONS);
	unsigned focus = 0;
	for (unsigned i = 0; i < count; i++)
		if (fw89_icon_theme_at(FW89_APP_ICONS, i, &info) && info.active) {
			focus = i;
			break;
		}
	fw89_title(s, fw89_tr("settings.icons"));
	fw89_list(s, count + 1, -1, icons_row, focus);
	back_softkeys(s, false);
}

static const struct fw89_screen_def icons_def = {
        .id = "icons", .build = icons_build, .activate = icons_activate};

#define STATUS_PACK_MAX 48
static char status_pack_names[STATUS_PACK_MAX][96];
static const char *status_pack_ptrs[STATUS_PACK_MAX + 1];
static unsigned status_pack_count;

static void status_pack_names_fill(void) {
	unsigned count = fw89_icon_theme_count(FW89_STATUS_ICONS);
	if (count > STATUS_PACK_MAX)
		count = STATUS_PACK_MAX;
	for (unsigned i = 0; i < count; i++) {
		struct fw89_icon_theme info;
		if (fw89_icon_theme_at(FW89_STATUS_ICONS, i, &info)) {
			snprintf(status_pack_names[i], sizeof(status_pack_names[i]), "%s", info.name);
			status_pack_ptrs[i] = status_pack_names[i];
		} else {
			status_pack_names[i][0] = 0;
			status_pack_ptrs[i] = status_pack_names[i];
		}
	}
	status_pack_count = count;
	status_pack_ptrs[count] = fw89_tr("settings.iconpack_install");
}

static const char *const status_bg_keys[] = {"settings.statusbar_bg_auto",
        "settings.statusbar_bg_transparent", "settings.statusbar_bg_translucent",
        "settings.statusbar_bg_gradient", "settings.statusbar_bg_solid"};

static void style_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	radio(r, fw89_tr(i ? "settings.style_gloss" : "settings.style_flat"),
	        fw89_style_relief() == (i == 1));
}

static void style_activate(fw89_screen *s, unsigned row) {
	(void)s;
	if (fw89_style_set_relief(row != 0))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void style_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.style"));
	fw89_list(s, 2, FW89_ROW_SINGLE, style_row, fw89_style_relief() ? 1 : 0);
	back_softkeys(s, false);
}

static const struct fw89_screen_def style_def = {
        .id = "style", .build = style_build, .activate = style_activate};

static void status_bg_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	radio(r, fw89_tr(status_bg_keys[i]), fw89_statusbar_bg_selected() == i);
}

static void status_bg_activate(fw89_screen *s, unsigned row) {
	(void)s;
	if (fw89_statusbar_bg_select(row))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void status_bg_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.statusbar_bg"));
	fw89_list(s, 5, FW89_ROW_SINGLE, status_bg_row, fw89_statusbar_bg_selected());
	back_softkeys(s, false);
}

static const struct fw89_screen_def status_bg_def = {
        .id = "statusbar-bg", .build = status_bg_build, .activate = status_bg_activate};

static bool status_import_done(fw89_screen *s, const char *path, void *ctx) {
	(void)s;
	if (fw89_icon_theme_install(FW89_STATUS_ICONS, path)) {
		fw89_toast(fw89_tr("settings.iconpack_bad"), FW89_ICON_WARNING);
		return false;
	}
	fw89_toast(fw89_tr("settings.iconpack_installed"), FW89_ICON_CHECK_CIRCLE);
	if (ctx)
		fw89_screen_rebuild(ctx);
	return true;
}

static void status_icon_chosen(fw89_screen *s, int index) {
	if (index < 0)
		return;
	if ((unsigned)index >= status_pack_count) {
		struct fw89_folder_pick pick = {
		        .title = fw89_tr("settings.iconpack_install"),
		        .start = "/card",
		        .done = status_import_done,
		};
		fw89_file_pick(fw89_screen_app(s), &pick, s);
		return;
	}
	if (fw89_statusbar_icon_select((unsigned)index))
		fw89_toast(fw89_tr("settings.save_failed"), FW89_ICON_WARNING);
}

static void status_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	r->kind = FW89_ROW_DOUBLE;
	r->tail = FW89_TAIL_NEXT;
	if (!i) {
		static char status_sub[96];
		unsigned pack = fw89_statusbar_icon_selected();
		struct fw89_icon_theme info;
		status_sub[0] = 0;
		if (fw89_icon_theme_at(FW89_STATUS_ICONS, pack, &info))
			snprintf(status_sub, sizeof(status_sub), "%s", info.name);
		r->icon = FW89_ICON_DEVICE_MOBILE;
		r->label = fw89_tr("settings.statusbar_icons");
		r->sub = status_sub;
	} else {
		unsigned mode = fw89_statusbar_bg_selected();
		r->icon = FW89_ICON_CIRCLE;
		r->label = fw89_tr("settings.statusbar_bg");
		r->sub = fw89_tr(status_bg_keys[mode < 5 ? mode : 0]);
	}
}

static void status_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.statusbar"));
	fw89_list(s, 2, FW89_ROW_DOUBLE, status_row, 0);
	back_softkeys(s, false);
}

static void status_activate(fw89_screen *s, unsigned row) {
	if (!row) {
		status_pack_names_fill();
		unsigned selected = fw89_statusbar_icon_selected();
		if (selected >= status_pack_count)
			selected = 0;
		fw89_sheet(s, fw89_tr("settings.statusbar_icons"), status_pack_ptrs,
		        status_pack_count + 1, selected, status_icon_chosen);
		return;
	}
	fw89_screen_push(fw89_screen_app(s), &status_bg_def, NULL);
}

static const struct fw89_screen_def statusbar_def = {
        .id = "statusbar", .build = status_build, .activate = status_activate};

static void display_activate(fw89_screen *s, unsigned row) {
	row += D_FIRST;
	if (row == D_THEME)
		fw89_screen_push(fw89_screen_app(s), &theme_def, NULL);
	else if (row == D_FONT)
		fw89_screen_push(fw89_screen_app(s), &typography_def, NULL);
	else if (row == D_ICONS)
		fw89_screen_push(fw89_screen_app(s), &icons_def, NULL);
	else if (row == D_STYLE)
		fw89_screen_push(fw89_screen_app(s), &style_def, NULL);
	else if (row == D_STATUSBAR)
		fw89_screen_push(fw89_screen_app(s), &statusbar_def, NULL);
	else if (row == D_BACKLIGHT)
		fw89_screen_push(fw89_screen_app(s), &backlight_def, NULL);
	else if (row == D_WALLPAPER && fw89_wallpaper_set(NULL) == 0)
		fw89_toast(fw89_tr("settings.wallpaper_done"), FW89_ICON_CHECK_CIRCLE);
	else if (row == D_CPU || row == D_RAM) {
		int id = row == D_CPU ? FW89_SYS_CPU_WIDGET : FW89_SYS_RAM_WIDGET;
		st_set(id, !st_get(id));
		fw89_list_set_focus(s, row - D_FIRST);
	}
}

static const struct fw89_screen_def display_def = {
        .id = "display", .build = display_build, .key = display_key, .activate = display_activate};

static const int16_t backlights[] = {10, 15, 30, 60, 120, 300};
#define N_BACKLIGHTS (sizeof(backlights) / sizeof(backlights[0]))

static void backlight_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char label[N_BACKLIGHTS][16];
	radio(r, st_duration(label[i], sizeof(label[i]), backlights[i]),
	        st_get(FW89_SYS_BACKLIGHT_S) == backlights[i]);
}

static void backlight_build(fw89_screen *s) {
	unsigned focus = 0;
	for (unsigned i = 0; i < N_BACKLIGHTS; i++)
		if (backlights[i] == st_get(FW89_SYS_BACKLIGHT_S))
			focus = i;
	fw89_title(s, fw89_tr("settings.backlight"));
	fw89_list(s, N_BACKLIGHTS, FW89_ROW_SINGLE, backlight_row, focus);
	back_softkeys(s, true);
}

static void backlight_activate(fw89_screen *s, unsigned row) {
	if (st_set(FW89_SYS_BACKLIGHT_S, backlights[row])) {
		fw89_screen_rebuild(s);
		return;
	}
	fw89_list_set_focus(s, row);
}

static const struct fw89_screen_def backlight_def = {
        .id = "backlight", .build = backlight_build, .activate = backlight_activate};

/* --- Language ------------------------------------------------------------------------------- */

enum {
	L_INTERFACE,
	L_ENGLISH,
	L_RUSSIAN,
	L_TAGS,
	L_LATIN1,
	L_CP1251,
	L_INPUT,
	L_T9,
	L_LEARN,
	L_NEXT,
	L_DICTIONARY,
	L_COUNT
};

static void language_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	switch (i) {
		case L_INPUT:
			r->kind = FW89_ROW_SECTION;
			r->label = fw89_tr("t9.input");
			break;
		case L_T9:
			toggle(r, "t9.predict", st_get(FW89_SYS_T9));
			break;
		case L_LEARN:
			toggle(r, "t9.learn", st_get(FW89_SYS_T9_LEARN));
			break;
		case L_NEXT:
			toggle(r, "t9.next", st_get(FW89_SYS_T9_NEXT));
			break;
		case L_DICTIONARY:
			r->label = fw89_tr("t9.dictionary");
			break;
		case L_INTERFACE:
		case L_TAGS:
			r->kind = FW89_ROW_SECTION;
			r->label = fw89_tr(i == L_TAGS ? "settings.tags" : "settings.interface");
			break;
		case L_ENGLISH:
		case L_RUSSIAN:
			/* Each language in its own. */
			radio(r, i == L_ENGLISH ? "English" : "Русский",
			        st_get(FW89_SYS_LANGUAGE) == (int32_t)(i - L_ENGLISH));
			break;
		default:
			r->kind = FW89_ROW_DOUBLE;
			radio(r, fw89_tr(i == L_LATIN1 ? "settings.latin1" : "settings.cp1251"),
			        st_get(FW89_SYS_LEGACY_CP1251) == (i == L_CP1251));
			r->sub = fw89_tr(i == L_LATIN1 ? "settings.latin1_sub" : "settings.cp1251_sub");
			break;
	}
}

static void language_build(fw89_screen *s) {
	/* The SDK rebuilds this screen before st_set returns. */
	load(FW89_SYS_LANGUAGE);
	fw89_title(s, fw89_tr("settings.language"));
	unsigned count = L_COUNT;
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
	count = L_INPUT;
#endif
	fw89_list(s, count, -1, language_row, L_ENGLISH + (unsigned)st_get(FW89_SYS_LANGUAGE));
	back_softkeys(s, true);
}

static void dictionary_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char word[FW89_T9_BYTES];
	if (i < 2)
		r->label = fw89_tr(i ? "t9.clear" : "t9.add");
	else if (fw89_t9_word(i - 2, word, sizeof(word)))
		r->label = word;
}

static void dictionary_build(fw89_screen *s) {
	char word[FW89_T9_BYTES];
	unsigned count = 0;
	while (fw89_t9_word(count, word, sizeof(word)))
		count++;
	fw89_title(s, fw89_tr("t9.dictionary"));
	fw89_list(s, count + 2, FW89_ROW_SINGLE, dictionary_row, 0);
	back_softkeys(s, true);
}

static bool add_word(fw89_screen *s, const char *text, const char **why) {
	(void)s;
	int ret = fw89_t9_add(text);
	if (ret)
		*why = fw89_tr(ret == -EINVAL ? "t9.invalid" : "t9.failed");
	return !ret;
}

static void delete_word(fw89_screen *s, bool yes) {
	if (!yes)
		return;
	unsigned i = fw89_list_focus(s);
	char word[FW89_T9_BYTES];
	if (i > 1 && !fw89_t9_word(i - 2, word, sizeof(word)))
		return;
	if (fw89_t9_delete(i == 1 ? NULL : word))
		fw89_error(fw89_tr("t9.failed"));
	fw89_screen_rebuild(s);
}

static void dictionary_activate(fw89_screen *s, unsigned i) {
	if (!i) {
		struct fw89_editor_def def = {
		        .title = fw89_tr("t9.add"), .max = FW89_T9_LENGTH, .done = add_word};
		fw89_editor_push(fw89_screen_app(s), &def, NULL);
		return;
	}
	char word[FW89_T9_BYTES];
	if (i > 1 && !fw89_t9_word(i - 2, word, sizeof(word)))
		return;
	struct fw89_dialog d = {.title = fw89_tr(i == 1 ? "t9.clear_all" : "t9.delete"),
	        .name = i == 1 ? NULL : word,
	        .left = fw89_tr("ui.ok"),
	        .right = fw89_tr("ui.cancel"),
	        .done = delete_word};
	fw89_dialog_show(s, &d);
}

static const struct fw89_screen_def dictionary = {
        .id = "dictionary", .build = dictionary_build, .activate = dictionary_activate};

static void language_activate(fw89_screen *s, unsigned row) {
	if (row == L_DICTIONARY) {
		fw89_screen_push(fw89_screen_app(s), &dictionary, NULL);
		return;
	}
	if (row >= L_T9 && row <= L_NEXT) {
		int id = FW89_SYS_T9 + row - L_T9;
		if (st_set(id, !st_get(id))) {
			fw89_error(fw89_tr("t9.failed"));
		}
	}
	if (row == L_ENGLISH || row == L_RUSSIAN) {
		/* Every screen is built again in the new language. */
		st_set(FW89_SYS_LANGUAGE, row - L_ENGLISH);
		return;
	}
	if (row == L_LATIN1 || row == L_CP1251)
		st_set(FW89_SYS_LEGACY_CP1251, row == L_CP1251);
	fw89_list_set_focus(s, row);
}

static const struct fw89_screen_def language_def = {
        .id = "language", .build = language_build, .activate = language_activate};

/* --- Keypad lock ---------------------------------------------------------------------------- */

static const int16_t autolocks[] = {0, 30, 60, 120, 300};
#define N_AUTOLOCKS (sizeof(autolocks) / sizeof(autolocks[0]))
/* Rows: a section, the times; with a slider, a section and its toggle. */
#define K_SLIDER_SECTION (1 + N_AUTOLOCKS)
#define K_SLIDER_LOCK    (2 + N_AUTOLOCKS)

static bool has_slider(void) {
	struct fw89_device d;
	fw89_device_info(&d);
	return d.slider;
}

static const char *autolock_text(char *buf, size_t len, int32_t s, const char *key) {
	char d[16];
	if (!s) {
		snprintf(buf, len, "%s", fw89_tr(key ? "settings.manual" : "settings.never"));
		return buf;
	}
	return st_subst(buf, len, key ? key : "settings.after", st_duration(d, sizeof(d), s));
}

static void keypad_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char label[N_AUTOLOCKS][24];
	if (i == 0 || i == K_SLIDER_SECTION) {
		r->kind = FW89_ROW_SECTION;
		r->label = fw89_tr(i ? "settings.slider" : "settings.lock_auto");
	} else if (i == K_SLIDER_LOCK) {
		toggle(r, "settings.lock_on_close", st_get(FW89_SYS_SLIDER_LOCK));
	} else {
		radio(r, autolock_text(label[i - 1], sizeof(label[i - 1]), autolocks[i - 1], NULL),
		        st_get(FW89_SYS_AUTOLOCK_S) == autolocks[i - 1]);
	}
}

static void keypad_build(fw89_screen *s) {
	unsigned focus = 1;
	for (unsigned i = 0; i < N_AUTOLOCKS; i++)
		if (autolocks[i] == st_get(FW89_SYS_AUTOLOCK_S))
			focus = 1 + i;
	fw89_title(s, fw89_tr("settings.keypad_lock"));
	fw89_list(s, has_slider() ? K_SLIDER_LOCK + 1 : K_SLIDER_SECTION, -1, keypad_row, focus);
	back_softkeys(s, true);
}

static void keypad_activate(fw89_screen *s, unsigned row) {
	if (row == K_SLIDER_LOCK)
		st_set(FW89_SYS_SLIDER_LOCK, !st_get(FW89_SYS_SLIDER_LOCK));
	else if (row >= 1 && row <= N_AUTOLOCKS)
		st_set(FW89_SYS_AUTOLOCK_S, autolocks[row - 1]);
	fw89_list_set_focus(s, row);
}

static const struct fw89_screen_def keypad_def = {
        .id = "keypad-lock", .build = keypad_build, .activate = keypad_activate};

/* --- Storage -------------------------------------------------------------------------------- */

enum {
	M_PHONE,
	M_CARD,
	M_RESCAN,
	M_SHOTS,
#ifdef FW89_ERASE_DRIVES
	M_ERASE,
	/* Only while a drive's format was cut (D125). */
	M_FORMAT_CUT,
#endif
	M_COUNT
};

/* The rows shown: no card row without a slot, no M_FORMAT_CUT without a drive to format. */
static unsigned storage_rows(void) {
	unsigned n = M_COUNT;
#ifdef FW89_ERASE_DRIVES
	if (!fw89_interrupted_drives())
		n--;
#endif
	return fw89_has_card_slot() ? n : n - 1;
}

static void storage_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	if (i >= M_CARD && !fw89_has_card_slot())
		i++;
	(void)s;
	static char sub[2][40];
#ifdef FW89_ERASE_DRIVES
	if (i == M_ERASE) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_WARNING;
		r->label = fw89_tr("settings.erase_drives");
		return;
	}
	if (i == M_FORMAT_CUT) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_WARNING;
		r->label = fw89_tr("settings.format_cut");
		return;
	}
#endif
	if (i == M_RESCAN) {
		r->kind = FW89_ROW_SINGLE;
		r->icon = FW89_ICON_MUSIC_NOTES;
		r->label = fw89_tr("settings.rescan");
		return;
	}
	if (i == M_SHOTS) {
		static char where[256];
		char chosen[256];
		fw89_screenshot_folder_chosen(chosen, sizeof(chosen));
		if (chosen[0])
			fw89_folder_display(where, sizeof(where), chosen);
		else
			snprintf(where, sizeof(where), "%s", fw89_tr("settings.default_location"));
		r->kind = FW89_ROW_DOUBLE;
		r->icon = FW89_ICON_FOLDER_SIMPLE;
		r->flags = FW89_ROW_DATA2;
		r->label = fw89_tr("settings.shots");
		r->sub = where;
		r->tail = FW89_TAIL_NEXT;
		return;
	}
	const char *dir = i == M_CARD ? FW89_DIR_CARD : FW89_DIR_DATA;
	uint64_t avail, total;
	r->kind = FW89_ROW_DOUBLE;
	r->flags = FW89_ROW_KV;
	r->label = fw89_tr(i == M_CARD ? "settings.card" : "settings.phone_memory");
	r->sub = st_free_text(sub[i], sizeof(sub[i]), dir);
	struct fw89_status st;
	fw89_status_get(&st);
	if ((i == M_PHONE || st.card == FW89_CARD_MOUNTED) && st_space(dir, &avail, &total))
		r->usage = (int16_t)((total - avail) * 1000 / total);
}

static void storage_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.storage"));
	fw89_list(s, storage_rows(), -1, storage_row, 0);
	back_softkeys(s, false);
}

static bool shots_chosen(fw89_screen *s, const char *path, void *ctx) {
	(void)s;
	(void)ctx;
	if (fw89_screenshot_folder_set(path)) {
		fw89_error(fw89_tr("settings.shots_failed"));
		return false;
	}
	return true;
}

/* Screenshot location (fw89_screenshot_folder): the folder picker, from the folder in use. */
static void shots_pick(fw89_screen *s) {
	char at[256];
	fw89_screenshot_folder(at, sizeof(at));
	struct fw89_folder_pick def = {.title = fw89_tr("settings.shots"),
	        .start = at,
	        .reset = fw89_tr("settings.default_location"),
	        .reset_sub = fw89_tr("settings.shots_default"),
	        .new_folder = true,
	        .done = shots_chosen};
	fw89_folder_pick(fw89_screen_app(s), &def, NULL);
}

static void storage_activate(fw89_screen *s, unsigned row) {
	if (row >= M_CARD && !fw89_has_card_slot())
		row++;
	if (row == M_SHOTS) {
		shots_pick(s);
		return;
	}
#ifdef FW89_ERASE_DRIVES
	if (row == M_ERASE) {
		fw89_app_start("storage-setup", NULL);
		return;
	}
	if (row == M_FORMAT_CUT) {
		fw89_app_start("storage-format", NULL);
		return;
	}
#endif
	if (row != M_RESCAN)
		return;
	if (fw89_media_rescan() == 0)
		fw89_toast(fw89_tr("settings.rescanning"), FW89_ICON_MUSIC_NOTES);
	else
		fw89_error(fw89_tr("settings.rescan_failed"));
}

static const struct fw89_screen_def storage_def = {
        .id = "storage", .build = storage_build, .activate = storage_activate};

/* --- Processor ----------------------------------------------------------------------------- */

static const char *mhz_text(char *buf, size_t len, const char *key, int32_t mhz) {
	char n[12];
	snprintf(n, sizeof(n), "%ld", (long)mhz);
	return st_subst(buf, len, key, n);
}

static void processor_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
	(void)s;
	static char label[N_CPU_CAPS][40];
	if (i == 0) {
		r->kind = FW89_ROW_SECTION;
		r->label = fw89_tr("settings.cpu_max");
		return;
	}
	r->kind = FW89_ROW_DOUBLE;
	/* 52 MHz only where the work allows: the SIM, calls and data lift it to 104 (D70). The narrow
	   screen has no room for "(best effort)" on the label: its second line says it. */
	const bool best = cpu_caps[i - 1] == 52;
	const bool narrow = fw89_ui_size(FW89_SIZE_SCREEN_W) < 200;
	const char *key = best && !narrow ? "settings.mhz_best" : "settings.mhz";
#ifdef FW89_SGOLD_FULL
	static const char *const subs[N_CPU_CAPS] = {"settings.cpu_top", "settings.cpu_default",
	        "settings.cpu_saving", "settings.cpu_slowest"};
#else
	static const char *const subs[N_CPU_CAPS] = {"settings.cpu_fastest", "settings.cpu_saving",
	        "settings.cpu_slowest"};
#endif
	r->sub = fw89_tr(best && narrow ? "settings.cpu_best_slowest" : subs[i - 1]);
	radio(r, mhz_text(label[i - 1], sizeof(label[i - 1]), key, cpu_caps[i - 1]),
	        st_get(FW89_SYS_CPU_MAX_MHZ) == cpu_caps[i - 1]);
}

static void processor_build(fw89_screen *s) {
	unsigned focus = 1;
	for (unsigned i = 0; i < N_CPU_CAPS; i++)
		if (cpu_caps[i] == st_get(FW89_SYS_CPU_MAX_MHZ))
			focus = 1 + i;
	fw89_title(s, fw89_tr("settings.processor"));
	fw89_list(s, 1 + N_CPU_CAPS, -1, processor_row, focus);
	back_softkeys(s, true);
}

static void processor_apply(fw89_screen *s, unsigned row) {
	if (row < 1 || row > N_CPU_CAPS)
		return;
	int32_t mhz = cpu_caps[row - 1];
	if (st_set(FW89_SYS_CPU_MAX_MHZ, mhz) < 0) {
		/* Saving the preference can fail after a successful clock change. */
		if (st_get(FW89_SYS_CPU_MAX_MHZ) != mhz) {
			fw89_error(fw89_tr("settings.cpu_failed"));
			fw89_screen_rebuild(s);
			return;
		}
	}
	fw89_list_set_focus(s, row);
}

static void processor_activate(fw89_screen *s, unsigned row) {
	processor_apply(s, row);
}

static const struct fw89_screen_def processor_def = {
        .id = "processor", .build = processor_build, .activate = processor_activate};

/* --- The list ------------------------------------------------------------------------------- */

enum {
	R_SOUND,
	R_DISPLAY,
	R_DATETIME,
	R_LANGUAGE,
	R_KEYPAD,
	R_STORAGE,
	R_PROCESSOR,
	R_RESET,
	R_ABOUT,
	R_APPS,
	R_BLUETOOTH,
	R_COUNT
};

static const struct {
	uint16_t icon;
	const char *label;
	const struct fw89_screen_def *def;
} rows[R_COUNT] = {
        [R_SOUND] = {FW89_ICON_SPEAKER_HIGH, "settings.sound", &sound_def},
        [R_DISPLAY] = {FW89_ICON_SUN, "settings.display", &display_def},
        [R_DATETIME] = {FW89_ICON_CLOCK, "settings.date_time", NULL},
        [R_LANGUAGE] = {FW89_ICON_GLOBE, "settings.language", &language_def},
        [R_KEYPAD] = {FW89_ICON_LOCK_SIMPLE, "settings.keypad_lock", &keypad_def},
        [R_STORAGE] = {FW89_ICON_FOLDER_SIMPLE, "settings.storage", &storage_def},
        [R_PROCESSOR] = {FW89_ICON_LIGHTNING, "settings.processor", &processor_def},
        [R_RESET] = {FW89_ICON_WARNING, "settings.reset", NULL},
        [R_ABOUT] = {FW89_ICON_INFO, "settings.about", NULL},
        [R_APPS] = {FW89_ICON_SQUARES_FOUR, "settings.apps", NULL},
        [R_BLUETOOTH] = {FW89_ICON_DEVICE_MOBILE, "settings.bluetooth", NULL},
};

#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
static const uint8_t s66_rows[] = {
        R_DISPLAY, R_DATETIME, R_LANGUAGE, R_STORAGE, R_PROCESSOR, R_ABOUT};
#define ROOT_COUNT (sizeof(s66_rows) / sizeof(s66_rows[0]))
#else
#define ROOT_COUNT (fw89_bluetooth_supported() ? R_COUNT : R_BLUETOOTH)
#endif

static void list_row(fw89_screen *s, unsigned i, struct fw89_row *r) {
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
	i = s66_rows[i];
#endif
	(void)s;
	static char sub[R_COUNT][48];
	char *b = sub[i];
	size_t n = sizeof(sub[i]);
	char d[16];
	r->icon = rows[i].icon;
	r->label = fw89_tr(rows[i].label);
	switch (i) {
		case R_SOUND:
			snprintf(b, n, "%s %ld · %s %ld", fw89_tr("settings.media"),
			        (long)st_get(FW89_SYS_VOLUME), fw89_tr("settings.tones"),
			        (long)st_get(FW89_SYS_KEY_TONES));
			break;
		case R_DISPLAY:
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
			snprintf(b, n, "132 × 176");
			break;
#endif
			snprintf(b, n, "%s %ld · %s", fw89_tr("settings.brightness"),
			        (long)st_get(FW89_SYS_BRIGHTNESS),
			        st_duration(d, sizeof(d), st_get(FW89_SYS_BACKLIGHT_S)));
			break;
		case R_DATETIME:
			datetime_now_text(b, n);
			break;
		case R_LANGUAGE:
			snprintf(b, n, "%s", fw89_tr("meta.name"));
			break;
		case R_KEYPAD:
			autolock_text(b, n, st_get(FW89_SYS_AUTOLOCK_S), "settings.auto_after");
			break;
		case R_STORAGE:
			st_free_text(b, n, FW89_DIR_DATA);
			break;
		case R_PROCESSOR:
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
			mhz_text(b, n, "settings.mhz", st_get(FW89_SYS_CPU_MAX_MHZ));
#else
			mhz_text(b, n, "settings.cpu_up_to", st_get(FW89_SYS_CPU_MAX_MHZ));
#endif
			break;
		case R_BLUETOOTH: {
			bt_summary(b, n);
			break;
		}
		case R_RESET:
			snprintf(b, n, "%s", fw89_tr("settings.reset_sub"));
			break;
		case R_APPS:
			if (fw89_store_available()) {
				uint32_t free_bytes, total;
				fw89_store_space(&free_bytes, &total);
				fw89_format_size(d, sizeof(d), free_bytes);
				snprintf(b, n, "%d %s · %s %s", fw89_store_count(),
				        fw89_tr("settings.apps_installed"), d, fw89_tr("files.apps_free"));
			} else {
				snprintf(b, n, "%s", fw89_tr("store.no_area"));
			}
			break;
		default: {
			struct fw89_device dev;
			fw89_device_info(&dev);
			snprintf(b, n, "FW89 %s", dev.version);
			break;
		}
	}
	r->sub = b;
}

static void list_build(fw89_screen *s) {
	fw89_title(s, fw89_tr("settings.name"));
	fw89_list(s, ROOT_COUNT, FW89_ROW_DOUBLE, list_row, 0);
	fw89_list_digits(s, true);
	back_softkeys(s, true);
}

static void load_all(void);

static void reset_done(fw89_screen *s, bool left) {
	if (!left)
		return;
	/* The wallpaper is a setting too; the picture it came from stays. */
	int ret = fw89_sys_reset();
	if (fw89_wallpaper_set(NULL) < 0 && !ret)
		ret = -1;
	load_all();
	if (ret)
		fw89_error(fw89_tr("settings.reset_failed"));
	else
		fw89_toast(fw89_tr("settings.reset_done"), FW89_ICON_CHECK_CIRCLE);
	fw89_screen_rebuild(s);
}

static void list_activate(fw89_screen *s, unsigned row) {
#if defined(FW89_SGOLD_FULL) && defined(FW89_RAMBOOT)
	row = s66_rows[row];
#endif
	fw89_app *app = fw89_screen_app(s);
	if (rows[row].def) {
		fw89_screen_push(app, rows[row].def, NULL);
	} else if (row == R_DATETIME) {
		datetime_push(app);
	} else if (row == R_ABOUT) {
		fw89_app_start("about", NULL);
	} else if (row == R_APPS) {
		fw89_app_start("apps", "manage");
	} else if (row == R_BLUETOOTH) {
		bt_push(app);
	} else if (row == R_RESET) {
		struct fw89_dialog d = {
		        .icon = FW89_ICON_WARNING,
		        .tone = FW89_TONE_WARN,
		        .title = fw89_tr("settings.reset_title"),
		        .text = fw89_tr("settings.reset_text"),
		        .left = fw89_tr("settings.reset_ok"),
		        .right = fw89_tr("ui.cancel"),
		        .done = reset_done,
		};
		fw89_dialog_show(s, &d);
	}
}

static const struct fw89_screen_def list_def = {
        .id = "settings", .build = list_build, .activate = list_activate};

/* --- The app -------------------------------------------------------------------------------- */

static void load_all(void) {
	for (int id = 1; id < SYS_COUNT; id++)
		load(id);
}

/* Back in front: the volume keys or another app may have changed something. */
static void settings_resume(fw89_app *app) {
	load_all();
	bt_resume(app);
}

static int settings_create(fw89_app *app) {
	load_all();
	fw89_subscribe(app, FW89_EV_MASK(FW89_EV_SETTING), on_event, NULL);
	return fw89_screen_push(app, &list_def, NULL) ? 0 : -ENOMEM;
}

static void settings_open(fw89_app *app, const char *arg) {
	if (!strcmp(arg, "main-menu")) {
		fw89_launcher_settings_open(app);
		return;
	}
	if (!strcmp(arg, "display")) {
		fw89_screen_push(app, &display_def, NULL);
		return;
	}
	if (!strcmp(arg, "bluetooth")) {
		bt_push(app);
		return;
	}
	bt_open(app, arg);
}

const struct fw89_app_def fw89_app_settings = {
        .id = "settings",
        .name = "settings.name",
        .status = "settings.status",
        .icon = FW89_ICON_GEAR_SIX,
        .create = settings_create,
        .resume = settings_resume,
        .pause = bt_pause,
        .open = settings_open,
};
