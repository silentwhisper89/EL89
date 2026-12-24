/* SPDX-License-Identifier: MIT */
#pragma once
#include "launcher.h"
#include "launcher_model.h"

void ui_launcher_draw_icon(lv_obj_t *box, const struct launcher_node *node, enum launcher_view mode,
        uint16_t fallback_icon, const char *pack, unsigned size, bool selected, bool available,
        bool animate, unsigned speed);
