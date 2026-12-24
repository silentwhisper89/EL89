/* SPDX-License-Identifier: MIT */
/* PORT 7cmOS/EL71: the launcher's saved layout used SQLite (Linux). For the firmware milestone
 * the store is read-only empty, so the launcher falls back to its factory layout. */
#include "launcher_store.h"
#include <errno.h>
#include <string.h>

int launcher_store_list(unsigned parent, struct launcher_record **rows, size_t *count) {
	(void)parent;
	if (rows)
		*rows = NULL;
	if (count)
		*count = 0;
	return -ENOSYS;
}

struct launcher_node launcher_store_node(const struct launcher_record *row) {
	struct launcher_node node;
	memset(&node, 0, sizeof(node));
	if (row) {
		node.id = row->id;
		node.title = row->title;
		node.target = row->target;
		node.route = row->route;
		node.kind = row->kind;
		node.folder = row->folder;
		node.art = row->art;
		node.icon = row->icon;
	}
	return node;
}

int launcher_store_add(unsigned parent, const struct launcher_node *node) {
	(void)parent;
	(void)node;
	return -ENOSYS;
}
int launcher_store_rename(unsigned key, const char *title) { (void)key; (void)title; return -ENOSYS; }
int launcher_store_remove(unsigned key, bool dissolve) { (void)key; (void)dissolve; return -ENOSYS; }
int launcher_store_move(unsigned key, unsigned parent, unsigned exchange) {
	(void)key; (void)parent; (void)exchange;
	return -ENOSYS;
}
int launcher_store_reset(void) { return -ENOSYS; }
