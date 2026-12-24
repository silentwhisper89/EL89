/* SPDX-License-Identifier: MIT */
#pragma once

#include <lvgl.h>
#include "font_render.h"

struct ui_ft_face;
struct ui_ft_face *ui_ft_create(lv_font_t *view, const void *data, size_t size, unsigned px,
        const lv_font_t *fallback, struct ui_font_options options);
void ui_ft_destroy(struct ui_ft_face *face);
