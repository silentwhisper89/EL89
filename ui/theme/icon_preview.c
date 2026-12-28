/* SPDX-License-Identifier: MIT */
/*
 * The preview strip under an icon pack's list: some of the focused pack's icons, decoded after
 * a short rest and drawn with the same fallback the UI uses. The pack is supplied by the screen
 * through fw89_icon_theme_preview().
 */
#include <stdio.h>
#include <string.h>

#include "ui/core.h"
#include "ui/icon7_pack.h"
#include "ui/icon7_theme.h"
#include "ui/icon_packages.h"
#include <fw89/icons.h>
#include <fw89/icons_theme.h>

#define PREVIEW_MAX      8
#define PREVIEW_DELAY_MS 120

struct ui_icon_preview {
	enum fw89_icon_group group;
	fw89_icon_theme_row_fn pack;
	char pending[FW89_ICON_PACK_ID_MAX];
	char shown[FW89_ICON_PACK_ID_MAX];
	bool have_shown;
	lv_timer_t *timer;
	lv_obj_t *strip;
};

static const struct {
	const char *id;
	uint16_t icon;
} preview_apps[] = {
        {"messages", FW89_ICON_FILE_TEXT},
        {"contacts", FW89_ICON_CARDS},
        {"music", FW89_ICON_MUSIC_NOTES},
        {"camera", FW89_ICON_FILE_IMAGE},
        {"settings", FW89_ICON_GEAR_SIX},
        {"gallery", FW89_ICON_FILE_IMAGE},
        {"files", FW89_ICON_FOLDER_SIMPLE},
        {"calendar", FW89_ICON_CALENDAR_BLANK},
};

static const uint16_t preview_system[] = {
        FW89_ICON_FOLDER_SIMPLE, FW89_ICON_FILE_TEXT, FW89_ICON_MUSIC_NOTE,
        FW89_ICON_GEAR_SIX, FW89_ICON_LOCK_SIMPLE, FW89_ICON_TRASH,
        FW89_ICON_GLOBE, FW89_ICON_WARNING,
};

static const uint16_t preview_status[] = {
        FW89_ICON_BATTERY_HIGH, FW89_ICON_BATTERY_LOW, FW89_ICON_SIM_CARD,
        FW89_ICON_BLUETOOTH, FW89_ICON_LOCK_SIMPLE, FW89_ICON_PLAY,
        FW89_ICON_PAUSE, FW89_ICON_AIRPLANE,
};

static unsigned preview_px(enum fw89_icon_group group) {
	return group == FW89_APP_ICONS     ? UI_TILE
	       : group == FW89_SYSTEM_ICONS ? UI_ICON_LIST
	                                    : UI_ICON_STATUS;
}

static unsigned preview_count(enum fw89_icon_group group) {
	unsigned px = preview_px(group);
	unsigned n = (unsigned)((UI_SCREEN_W - 2 * UI_PAD + UI_SPACE_XS) /
	                        (px + UI_SPACE_XS));
	return n > PREVIEW_MAX ? PREVIEW_MAX : n;
}

static void preview_image(lv_obj_t *cell, const lv_image_dsc_t *dsc, bool mono,
        enum ui_color color) {
	lv_obj_t *o = lv_image_create(cell);
	lv_image_set_src(o, dsc);
	if (mono) {
		lv_obj_set_style_image_recolor(o, ui_color(color), 0);
		lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
	}
	lv_obj_center(o);
}

static void preview_draw(struct ui_icon_preview *p, const char *id) {
	if (!p->strip)
		return;
	lv_obj_clean(p->strip);
	unsigned count = preview_count(p->group);
	unsigned px = preview_px(p->group);
	for (unsigned i = 0; i < count; i++) {
		lv_obj_t *cell = ui_box(p->strip);
		lv_obj_set_size(cell, px, px);
		const lv_image_dsc_t *img = NULL;
		bool mono = false;
		uint16_t glyph;
		enum ui_color color;
		if (p->group == FW89_APP_ICONS) {
			color = UI_C_MENU_ICON;
			glyph = preview_apps[i].icon | FW89_ICON_FILL;
			img = ui_icon_pack_image_for_ex(id, preview_apps[i].id,
			        UI_DENSITY_COMPACT, &mono);
			if (!img) {
				lv_obj_set_style_radius(cell, UI_RADIUS_M, 0);
				ui_set_bg(cell, UI_C_ACCENT_MUTED, LV_OPA_COVER);
			}
		} else if (p->group == FW89_SYSTEM_ICONS) {
			color = UI_C_TEXT_PRIMARY;
			glyph = preview_system[i];
			img = ui_icon7_system_image_for(id, glyph, px, &mono);
		} else {
			color = UI_C_STATUSBAR_FOREGROUND;
			glyph = preview_status[i] | FW89_ICON_FILL;
			img = ui_icon7_status_image_for(id, preview_status[i], px, &mono);
			if (!img) {
				bool system_mono = false;
				img = ui_icon7_system_image(preview_status[i], px, &system_mono);
				if (img)
					mono = system_mono;
			}
		}
		if (img) {
			preview_image(cell, img, mono, color);
		} else if (p->group == FW89_APP_ICONS) {
			lv_obj_center(ui_icon_own(cell, glyph, UI_IS_MENU, color));
		} else if (p->group == FW89_SYSTEM_ICONS) {
			lv_obj_center(ui_icon_own(cell, glyph, UI_IS_LIST, color));
		} else {
			lv_obj_center(ui_icon_own(cell, glyph, UI_IS_STATUS, color));
		}
	}
	ui_changed();
}

static void preview_cancel(struct ui_icon_preview *p) {
	if (p->timer) {
		lv_timer_delete(p->timer);
		p->timer = NULL;
	}
}

static void preview_step(lv_timer_t *t) {
	struct ui_icon_preview *p = lv_timer_get_user_data(t);
	p->timer = NULL;
	lv_timer_delete(t);
	if (!p->strip)
		return;
	snprintf(p->shown, sizeof(p->shown), "%s", p->pending);
	p->have_shown = true;
	preview_draw(p, p->shown);
}

void ui_icon_preview_follow(fw89_screen *s) {
	struct ui_icon_preview *p = s->preview;
	if (!p || !p->strip)
		return;
	const char *id = p->pack ? p->pack(s, s->list.focus) : "";
	if (!id)
		id = "";
	if (p->have_shown && !strcmp(p->shown, id)) {
		preview_cancel(p);
		return;
	}
	if (p->timer && !strcmp(p->pending, id))
		return;
	preview_cancel(p);
	snprintf(p->pending, sizeof(p->pending), "%s", id);
	p->timer = lv_timer_create(preview_step, PREVIEW_DELAY_MS, p);
	if (!p->timer) {
		snprintf(p->shown, sizeof(p->shown), "%s", p->pending);
		p->have_shown = true;
		preview_draw(p, p->shown);
	}
}

int32_t ui_icon_preview_height(const fw89_screen *s) {
	if (!s->preview)
		return 0;
	return (int32_t)preview_px(s->preview->group) + 2 * UI_SPACE_S;
}

static void strip_gone(lv_event_t *e) {
	struct ui_icon_preview *p = lv_event_get_user_data(e);
	p->strip = NULL;
	preview_cancel(p);
}

void ui_icon_preview_build(fw89_screen *s) {
	struct ui_icon_preview *p = s->preview;
	if (!p)
		return;
	int32_t h = ui_icon_preview_height(s);
	p->strip = ui_row(s->bodyobj, UI_SPACE_XS);
	lv_obj_set_size(p->strip, UI_SCREEN_W, h);
	lv_obj_set_y(p->strip, ui_body_height(s) - h);
	lv_obj_set_style_pad_hor(p->strip, UI_PAD, 0);
	lv_obj_set_flex_align(p->strip, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
	        LV_FLEX_ALIGN_CENTER);
	ui_set_bg(p->strip, UI_C_SURFACE, LV_OPA_COVER);
	lv_obj_add_event_cb(p->strip, strip_gone, LV_EVENT_DELETE, p);
}

void ui_icon_preview_free(fw89_screen *s) {
	struct ui_icon_preview *p = s->preview;
	if (!p)
		return;
	preview_cancel(p);
	lv_free(p);
	s->preview = NULL;
}

void fw89_icon_theme_preview(
        fw89_screen *s, enum fw89_icon_group group, fw89_icon_theme_row_fn pack) {
	if (!s || (unsigned)group >= FW89_ICON_GROUPS)
		return;
	if (!s->preview)
		s->preview = lv_malloc_zeroed(sizeof(*s->preview));
	if (!s->preview)
		return;
	s->preview->group = group;
	s->preview->pack = pack;
}
