/* SPDX-License-Identifier: MIT */
#pragma once

#include <fw89/icons_theme.h>

#define UI_SIEMENS_SUBJECTS "builtin.siemens_subjects"

bool ui_icon_pack_exists(enum fw89_icon_group group, const char *id);
const char *ui_icon_selection(enum fw89_icon_group group);
