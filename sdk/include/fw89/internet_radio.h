/* SPDX-License-Identifier: MIT */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define FW89_STRUCT_V_RADIO_STATION 1
struct fw89_radio_station {
	int64_t id;
	char name[121], url[241];
};

/* The caller frees the catalogue. Save creates a station when id is zero. */
int fw89_radio_list(struct fw89_radio_station **rows, size_t *count);
int fw89_radio_save(const struct fw89_radio_station *station);
int fw89_radio_remove(int64_t id);
