/* SPDX-License-Identifier: MIT */
#pragma once
#include "ui/core.h"

/* The launcher reads the existing registry and hands launches back to it. */
const struct fw89_app_def *ui_launcher_app(const char *id, bool *running);
const struct fw89_app_def *ui_launcher_registered(unsigned index);
int ui_launcher_start(const char *id, const char *route);
void ui_launcher_switcher(void);
int ui_launcher_session(const struct fw89_app_def *def);

void ui_launcher_enter(void);
void ui_launcher_enter_quick(void);
void ui_launcher_build(fw89_screen *s);
void ui_launcher_body(fw89_screen *s, lv_obj_t *body);
bool ui_launcher_key(fw89_screen *s, const struct fw89_key *k);
void ui_launcher_badges(fw89_screen *s);
void ui_launcher_search(void);
void ui_launcher_sample(fw89_screen *s, lv_obj_t *body);
void fw89_launcher_settings_open(fw89_app *app);
