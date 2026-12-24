/* SPDX-License-Identifier: MIT */
#pragma once
#include "launcher_model.h"
#include <stdbool.h>

enum { LAUNCH_USER_FOLDER = 100 };
struct launcher_record {
	unsigned key, parent, folder;
	uint8_t kind, art;
	uint16_t icon;
	char id[40], title[97], target[40], route[48];
};

int launcher_store_list(unsigned parent, struct launcher_record **rows, size_t *count);
struct launcher_node launcher_store_node(const struct launcher_record *row);
int launcher_store_add(unsigned parent, const struct launcher_node *node);
int launcher_store_rename(unsigned key, const char *title);
int launcher_store_remove(unsigned key, bool dissolve);
int launcher_store_move(unsigned key, unsigned parent, unsigned exchange);
int launcher_store_reset(void);
