/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdio.h>

#define FW89_SESSION_LIMIT 256
#define FW89_SESSION_MANIFEST "media-session.tsv"
#define FW89_STRUCT_V_SESSION_ITEM 1
struct fw89_session_item {
	char url[512], title[128], artist[128], album[128];
};
