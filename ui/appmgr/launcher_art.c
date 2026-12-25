/* SPDX-License-Identifier: MIT */
/* The 7cmOS launcher's tile artwork: the old Classic app bitmaps when the selected pack has
   them, otherwise the current font glyphs. A focused icon runs the old motion profile; icon
   packs here are static, so there are no frame sequences to play. */
#include "launcher_art.h"
#include "launcher_compat.h"
#include "ui/icon_packages.h"
#include <string.h>

enum { MOTION_STEPS = 7, MOTION_SUBSTEPS = 4, MOTION_WEIGHT = 16 };

struct motion_profile {
	const char *pack;
	int8_t x, y, angle, zoom;
};

static const struct motion_profile profiles[] = {
        {NULL, 0, -3, 0, 7},
        {"el89.classic.menu", 0, -3, 6, 6},
        {"builtin.classic", 0, -3, 6, 6},
        {"el89.siemens.menu", 0, -3, -3, 5},
        {"builtin.menu-siemens", 0, -3, -3, 5},
        {"builtin.crystal", -2, -3, -5, 6},
        {"builtin.tango", 2, -2, 4, 5},
        {"builtin.oxygen", 0, -2, 0, 9},
        {"builtin.silver", 2, -1, -6, 4},
        {"builtin.glyph", 0, -3, 0, 8},
        {"builtin.outline", -2, -1, 0, 6},
        {"builtin.retro_pixel", 0, -3, 0, 0},
        {"builtin.isometric", 2, -3, 0, 2},
        {"builtin.asha", -2, -2, 0, 5},
};

struct motion {
	const struct motion_profile *profile;
	int32_t scale;
};

static const char *art_key(const struct launcher_node *node) {
	if (node->kind == LAUNCH_FOLDER || node->kind == LAUNCH_COLLECTION) {
		switch (node->folder) {
		case LAUNCH_ORGANIZER: return "menu.organizer";
		case LAUNCH_GAMES: return "menu.games";
		case LAUNCH_EXTRAS: return "menu.extras";
		case LAUNCH_INSTALLED: return "menu.installed";
		case LAUNCH_QUICK: return "menu.quick";
		default: return "menu.folder";
		}
	}
	return node->target;
}

static const struct motion_profile *motion_profile(const char *pack) {
	if (pack)
		for (unsigned i = 1; i < sizeof(profiles) / sizeof(*profiles); i++)
			if (!strcmp(pack, profiles[i].pack))
				return &profiles[i];
	return &profiles[0];
}

static void motion_frame(void *object, int32_t frame) {
	static const int8_t lift[] = {0, 1, 3, 4, 3, 1, 0, 0};
	static const int8_t lean[] = {0, 2, 4, 1, -2, -1, 0, 0};
	lv_obj_t *image = object;
	struct motion *m = lv_obj_get_user_data(image);

	if (!m)
		return;
	if (ui_power.dark) {
		lv_anim_delete(image, motion_frame);
		frame = 0;
	}
	const struct motion_profile *p = m->profile;
	unsigned left = (unsigned)frame / MOTION_SUBSTEPS;
	unsigned right = left < MOTION_STEPS ? left + 1 : left;
	int offset = frame % MOTION_SUBSTEPS;
	int x = lean[left] * (MOTION_SUBSTEPS - offset) + lean[right] * offset;
	int y = lift[left] * (MOTION_SUBSTEPS - offset) + lift[right] * offset;
	int32_t scale = m->scale;

	lv_obj_set_style_translate_x(image, p->x * x / MOTION_WEIGHT, 0);
	lv_obj_set_style_translate_y(image, p->y * y / MOTION_WEIGHT, 0);
	lv_image_set_rotation(image, p->angle * x * 10 / MOTION_WEIGHT);
	lv_image_set_scale(image, scale + scale * p->zoom * y / (100 * MOTION_WEIGHT));
}

static void discard_motion(lv_event_t *event) {
	lv_obj_t *image = lv_event_get_current_target(event);
	struct motion *m = lv_obj_get_user_data(image);

	lv_anim_delete(image, motion_frame);
	if (m)
		lv_free(m);
}

/* A .7cicons animation: its frames are cached by icon7.c and stay valid for the
   life of the firmware. The frame set is copied onto the image object so its
   animation callbacks can find it, and freed with the image. */
struct frame_animation {
	struct ui_icon_animation anim;
	const lv_image_dsc_t *still;
	bool still_mono;
	lv_color_t tint;
};

static void tint_image(lv_obj_t *image, lv_color_t color, bool mono) {
	lv_obj_set_style_image_recolor(image, color, 0);
	lv_obj_set_style_image_recolor_opa(image, mono ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

static void frame_step(void *object, int32_t frame) {
	lv_obj_t *image = object;
	struct frame_animation *a = lv_obj_get_user_data(image);
	if (!a || !a->anim.count)
		return;
	if (ui_power.dark) {
		lv_anim_delete(image, frame_step);
		if (a->still) {
			lv_image_set_src(image, a->still);
			tint_image(image, a->tint, a->still_mono);
		}
		return;
	}
	unsigned at = frame < 0 ? 0 : (unsigned)frame;
	if (at >= a->anim.count)
		at = a->anim.count - 1;
	lv_image_set_src(image, a->anim.frames[at]);
}

static void frames_done(lv_anim_t *anim) {
	lv_obj_t *image = anim->var;
	struct frame_animation *a = lv_obj_get_user_data(image);
	if (!a || !a->still)
		return;
	lv_image_set_src(image, a->still);
	tint_image(image, a->tint, a->still_mono);
}

static void discard_frames(lv_event_t *event) {
	lv_obj_t *image = lv_event_get_current_target(event);
	struct frame_animation *a = lv_obj_get_user_data(image);
	lv_anim_delete(image, frame_step);
	lv_free(a);
}

static void animate_icon(lv_obj_t *image, const char *pack, unsigned speed) {
	static const unsigned ms[] = {440, 640, 880};
	struct motion *m = lv_malloc(sizeof(*m));

	if (!m)
		return;
	m->profile = motion_profile(pack);
	m->scale = lv_image_get_scale(image);
	lv_obj_set_user_data(image, m);
	lv_obj_add_event_cb(image, discard_motion, LV_EVENT_DELETE, NULL);

	lv_anim_t anim;
	lv_anim_init(&anim);
	lv_anim_set_var(&anim, image);
	lv_anim_set_exec_cb(&anim, motion_frame);
	lv_anim_set_values(&anim, 0, MOTION_STEPS * MOTION_SUBSTEPS);
	lv_anim_set_duration(&anim, ms[speed < 3 ? speed : 1]);
	lv_anim_start(&anim);
}

static void play_animation(lv_obj_t *image, struct frame_animation *a) {
	lv_anim_t anim;
	lv_anim_init(&anim);
	lv_anim_set_var(&anim, image);
	lv_anim_set_exec_cb(&anim, frame_step);
	lv_anim_set_completed_cb(&anim, frames_done);
	lv_anim_set_values(&anim, 0, (int32_t)a->anim.count);
	lv_anim_set_duration(&anim, a->anim.count * 1000u / a->anim.fps);
	lv_anim_start(&anim);
}

void ui_launcher_draw_icon(lv_obj_t *box, const struct launcher_node *node, enum launcher_view mode,
        uint16_t fallback_icon, const char *pack, unsigned size, bool selected, bool available,
        bool animate, unsigned speed) {
	(void)size;
	bool hero = mode == LAUNCH_HERO;
	bool grid = mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN || mode == LAUNCH_LEGACY_GRID || hero;
	bool compact = !grid;
	const char *key = art_key(node);
	bool mono = false;
	const lv_image_dsc_t *art = key && available
	        ? ui_icon_pack_image_for_ex(pack, key, compact, &mono)
	        : NULL;
	if (art && selected && animate && key &&
	        (mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN || hero)) {
		struct ui_icon_animation anim;
		bool anim_mono = false;
		if (ui_icon_pack_animation_for(pack, key, compact, &anim, &anim_mono) &&
		        anim.count > 1) {
			struct frame_animation *a = lv_malloc_zeroed(sizeof(*a));
			if (a) {
				a->anim = anim;
				a->still = art;
				a->still_mono = mono;
				a->tint = ui_color(UI_C_MENU_SELECTION_FOREGROUND);
				lv_obj_t *image = lv_image_create(box);
				lv_image_set_src(image, a->anim.frames[0]);
				lv_obj_align(image, LV_ALIGN_CENTER, 0, 0);
				if (anim_mono)
					tint_image(image, a->tint, true);
				lv_obj_set_user_data(image, a);
				lv_obj_add_event_cb(image, discard_frames, LV_EVENT_DELETE, NULL);
				play_animation(image, a);
				return;
			}
		}
	}
	if (art) {
		lv_obj_t *image = lv_image_create(box);
		lv_image_set_src(image, art);
		lv_obj_align(image, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
		if (mono)
			tint_image(image, ui_color(selected ? UI_C_MENU_SELECTION_FOREGROUND : UI_C_ACCENT),
			        true);
		if (selected && animate &&
		        (mode == LAUNCH_CLASSIC || mode == LAUNCH_SYMBIAN || hero))
			animate_icon(image, pack, speed);
		return;
	}
	lv_obj_t *icon = ui_icon(box, fallback_icon, hero ? UI_IS_HERO : grid ? UI_IS_MENU : UI_IS_LIST,
	        available ? (selected ? UI_C_MENU_SELECTION_FOREGROUND : UI_C_ACCENT) : UI_C_TEXT3);
	lv_obj_align(icon, grid ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID, 0, 0);
}
