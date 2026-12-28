/* SPDX-License-Identifier: MIT */
/*
 * Installed .7cicons icon packs: scan /data/Icons7, decode pictures on demand and keep
 * them in a small cache. The ZIP/manifest/PNG reader is in icon7_pack.c.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "ui/core.h"
#include "ui/icon7.h"
#include "ui/icon7_builtin.h"
#include "ui/icon7_pack.h"

#define ICON7_DIR      "/data/Icons7"
#define ICON7_EXT      ".7cicons"
#define ICON7_TMP      ICON7_DIR "/.icon7.tmp"
#define ICON7_MARKER   ICON7_DIR "/.defaults"
#define ICON7_PATH_LEN 160
#define ICON7_KEY_LEN  96
#define ICON7_STEP     8192

struct icon7_meta {
	char id[FW89_ICON_PACK_ID_MAX];
	char name[96], version[32];
	char fallback[FW89_ICON_PACK_ID_MAX];
	char path[ICON7_PATH_LEN];
	enum icon7_group group;
	bool mono;
};

struct icon7_image {
	struct icon7_image *next;
	char pack[FW89_ICON_PACK_ID_MAX];
	uint8_t group;
	char key[ICON7_KEY_LEN];
	uint16_t size;
	uint8_t frame;
	bool mono;
	lv_image_dsc_t dsc;
	uint8_t px[];
};

static struct icon7_meta metas[FW89_ICON_PACK_MAX];
static unsigned meta_count;
static bool loaded;
static struct ui_pack *opened;
static enum icon7_group opened_group;
static char opened_id[FW89_ICON_PACK_ID_MAX];
static struct icon7_image *images;

static void close_opened(void) {
	if (opened)
		ui_pack_close(opened);
	opened = NULL;
	opened_group = ICON7_APPS;
	opened_id[0] = '\0';
}

/* The old decoded pictures are dropped when their pack is replaced, so that a new
   version doesn't keep showing the old art. */
static void forget_images(enum icon7_group group, const char *id) {
	struct icon7_image **pp = &images;
	while (*pp) {
		struct icon7_image *im = *pp;
		if (im->group == (uint8_t)group && !strcmp(im->pack, id)) {
			*pp = im->next;
			free(im);
		} else {
			pp = &im->next;
		}
	}
}

static bool ends_with(const char *s, const char *suffix) {
	size_t n = strlen(s), m = strlen(suffix);
	return n >= m && !strcmp(s + n - m, suffix);
}

static int compare_meta(const void *a, const void *b) {
	const struct icon7_meta *x = a, *y = b;
	if (x->group != y->group)
		return x->group < y->group ? -1 : 1;
	return strcmp(x->id, y->id);
}

static void scan(void) {
	DIR *dir = opendir(ICON7_DIR);
	meta_count = 0;
	if (!dir)
		return;
	struct dirent *e;
	while ((e = readdir(dir)) && meta_count < FW89_ICON_PACK_MAX) {
		if (e->d_name[0] == '.' || !ends_with(e->d_name, ICON7_EXT))
			continue;
		char path[ICON7_PATH_LEN];
		int n = snprintf(path, sizeof(path), "%s/%s", ICON7_DIR, e->d_name);
		if (n < 0 || (size_t)n >= sizeof(path))
			continue;
		struct stat st;
		if (stat(path, &st) || !S_ISREG(st.st_mode))
			continue;
		struct ui_pack *p = NULL;
		if (ui_pack_open(path, &p))
			continue;
		bool duplicate = false;
		for (unsigned i = 0; i < meta_count; i++)
			if (!strcmp(metas[i].id, p->info.id)) {
				duplicate = true;
				break;
			}
		if (!duplicate) {
			struct icon7_meta *m = &metas[meta_count++];
			memset(m, 0, sizeof(*m));
			snprintf(m->id, sizeof(m->id), "%s", p->info.id);
			snprintf(m->name, sizeof(m->name), "%s", p->info.name);
			snprintf(m->version, sizeof(m->version), "%s", p->info.version);
			snprintf(m->fallback, sizeof(m->fallback), "%s", p->info.fallback);
			snprintf(m->path, sizeof(m->path), "%s", path);
			m->group = p->info.group;
			m->mono = p->mono;
		}
		ui_pack_close(p);
	}
	closedir(dir);
	qsort(metas, meta_count, sizeof(metas[0]), compare_meta);
}

/* The free packs ship in the image; put them into /data/Icons7 on first use or
   when the image's set changes. A marker avoids rewriting them on every start. */
static uint64_t defaults_hash(void) {
	uint64_t h = 0xCBF29CE484222325ull;
	for (const struct icon7_default *d = icon7_defaults; d->id; d++) {
		for (const char *p = d->id; *p; p++)
			h = (h ^ (uint8_t)*p) * 1099511628211ull;
		h = (h ^ 0xffu) * 1099511628211ull;
		for (size_t i = 0; i < d->len; i++)
			h = (h ^ d->data[i]) * 1099511628211ull;
	}
	return h;
}

static bool defaults_current(uint64_t hash) {
	char want[20], have[20];
	snprintf(want, sizeof(want), "%016llx", (unsigned long long)hash);
	int fd = open(ICON7_MARKER, O_RDONLY);
	if (fd < 0)
		return false;
	ssize_t n = read(fd, have, sizeof(have));
	close(fd);
	return n > 0 && (size_t)n == strlen(want) && !memcmp(have, want, (size_t)n);
}

static bool default_id(const char *id) {
	for (const struct icon7_default *d = icon7_defaults; d->id; d++)
		if (!strcmp(d->id, id))
			return true;
	return false;
}

/* The data filesystem does not rename over an existing file: remove it first. */
static int replace_file(const char *src, const char *dst) {
	if (!rename(src, dst))
		return 0;
	if (errno != EEXIST)
		return -errno;
	if (unlink(dst) < 0 && errno != ENOENT)
		return -errno;
	return rename(src, dst) ? -errno : 0;
}

static bool write_default(const struct icon7_default *d) {
	char path[ICON7_PATH_LEN];
	int n = snprintf(path, sizeof(path), "%s/%s%s", ICON7_DIR, d->id, ICON7_EXT);
	if (n < 0 || (size_t)n >= sizeof(path))
		return false;
	int fd = open(ICON7_DIR "/.builtin.tmp", O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return false;
	size_t done = 0;
	int ret = 0;
	while (done < d->len) {
		ssize_t w = write(fd, d->data + done, d->len - done);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			ret = -errno;
			break;
		}
		if (!w) {
			ret = -EIO;
			break;
		}
		done += (size_t)w;
	}
	if (close(fd) && !ret)
		ret = -errno;
	if (!ret)
		ret = replace_file(ICON7_DIR "/.builtin.tmp", path);
	if (ret) {
		unlink(ICON7_DIR "/.builtin.tmp");
		return false;
	}
	return true;
}

static void write_defaults(void) {
	if (mkdir(ICON7_DIR, 0755) && errno != EEXIST)
		return;
	uint64_t hash = defaults_hash();
	bool refresh = !defaults_current(hash);
	bool ok = true;
	for (const struct icon7_default *d = icon7_defaults; d->id; d++) {
		char path[ICON7_PATH_LEN];
		int n = snprintf(path, sizeof(path), "%s/%s%s", ICON7_DIR, d->id, ICON7_EXT);
		if (n < 0 || (size_t)n >= sizeof(path)) {
			ok = false;
			continue;
		}
		if (!refresh && !access(path, F_OK))
			continue;
		if (!write_default(d))
			ok = false;
	}
	if (!ok)
		return;
	char marker[20];
	snprintf(marker, sizeof(marker), "%016llx", (unsigned long long)hash);
	int fd = open(ICON7_MARKER, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return;
	size_t len = strlen(marker);
	if (write(fd, marker, len) != (ssize_t)len)
		unlink(ICON7_MARKER);
	close(fd);
}

void icon7_reload(void) {
	close_opened();
	meta_count = 0;
	loaded = true;
	write_defaults();
	scan();
}

static void ensure_loaded(void) {
	if (!loaded)
		icon7_reload();
}

static struct icon7_meta *meta_of(enum icon7_group group, const char *id) {
	if (!id || (unsigned)group >= ICON7_GROUPS)
		return NULL;
	for (unsigned i = 0; i < meta_count; i++)
		if (metas[i].group == group && !strcmp(metas[i].id, id))
			return &metas[i];
	return NULL;
}

unsigned icon7_count_group(enum icon7_group group) {
	if ((unsigned)group >= ICON7_GROUPS)
		return 0;
	ensure_loaded();
	unsigned n = 0;
	for (unsigned i = 0; i < meta_count; i++)
		if (metas[i].group == group)
			n++;
	return n;
}

bool icon7_at_group(enum icon7_group group, unsigned row, struct fw89_icon_theme *out) {
	if (!out || (unsigned)group >= ICON7_GROUPS)
		return false;
	ensure_loaded();
	for (unsigned i = 0; i < meta_count; i++) {
		if (metas[i].group != group)
			continue;
		if (row--)
			continue;
		struct icon7_meta *m = &metas[i];
		memset(out, 0, sizeof(*out));
		snprintf(out->id, sizeof(out->id), "%s", m->id);
		snprintf(out->name, sizeof(out->name), "%s", m->name);
		snprintf(out->version, sizeof(out->version), "%s", m->version);
		out->installed = true;
		return true;
	}
	return false;
}

bool icon7_exists_group(enum icon7_group group, const char *id) {
	ensure_loaded();
	return meta_of(group, id) != NULL;
}

bool icon7_path_group(enum icon7_group group, const char *id, char *path, size_t len) {
	if (!path || !len)
		return false;
	ensure_loaded();
	struct icon7_meta *m = meta_of(group, id);
	if (!m || strlen(m->path) + 1 > len)
		return false;
	strcpy(path, m->path);
	return true;
}

bool icon7_builtin_id(const char *id) {
	return id && default_id(id);
}

bool icon7_mono_group(enum icon7_group group, const char *id) {
	ensure_loaded();
	struct icon7_meta *m = meta_of(group, id);
	return m && m->mono;
}

unsigned icon7_count(void) {
	return icon7_count_group(ICON7_APPS);
}

bool icon7_at(unsigned row, struct fw89_icon_theme *out) {
	return icon7_at_group(ICON7_APPS, row, out);
}

bool icon7_exists(const char *id) {
	return icon7_exists_group(ICON7_APPS, id);
}

bool icon7_mono(const char *id) {
	return icon7_mono_group(ICON7_APPS, id);
}

/* The pack of ID, opened and with its file held. */
static struct ui_pack *open_for(enum icon7_group group, const char *id) {
	ensure_loaded();
	struct icon7_meta *m = meta_of(group, id);
	if (!m)
		return NULL;
	if (opened && opened_group == group && !strcmp(opened_id, id))
		return opened;
	close_opened();
	struct ui_pack *p = NULL;
	int ret = ui_pack_open(m->path, &p);
	if (!ret)
		ret = ui_pack_hold(p);
	if (ret) {
		if (p)
			ui_pack_close(p);
		return NULL;
	}
	opened = p;
	opened_group = group;
	snprintf(opened_id, sizeof(opened_id), "%s", id);
	return p;
}

int icon7_preload_group(enum icon7_group group, const char *id) {
	return open_for(group, id) ? 0 : -ENOENT;
}

int icon7_preload(const char *id) {
	return icon7_preload_group(ICON7_APPS, id);
}

static struct icon7_image *find_image(enum icon7_group group,
        const char *pack, const char *key, unsigned size, unsigned frame) {
	for (struct icon7_image *im = images; im; im = im->next)
		if (im->group == (uint8_t)group && !strcmp(im->pack, pack) &&
		        !strcmp(im->key, key) && im->size == size && im->frame == frame)
			return im;
	return NULL;
}

static struct icon7_image *load_image(enum icon7_group group,
        const struct ui_pack *p, const struct ui_pack_item *it) {
	const char *key = p->keys + it->key;
	struct icon7_image *im = find_image(group, p->info.id, key, it->size, it->frame);
	if (im)
		return im;
	size_t bytes = ui_pack_bytes(p, it);
	im = calloc(1, sizeof(*im) + bytes);
	if (!im)
		return NULL;
	if (ui_pack_pixels(p, it, im->px)) {
		free(im);
		return NULL;
	}
	im->group = (uint8_t)group;
	im->pack[0] = '\0';
	snprintf(im->pack, sizeof(im->pack), "%s", p->info.id);
	snprintf(im->key, sizeof(im->key), "%s", key);
	im->size = it->size;
	im->frame = it->frame;
	im->mono = p->mono;
	im->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
	im->dsc.header.cf = p->mono ? LV_COLOR_FORMAT_A8 : LV_COLOR_FORMAT_RGB565A8;
	im->dsc.header.w = im->dsc.header.h = it->size;
	im->dsc.header.stride = it->size * (p->mono ? 1u : 2u);
	im->dsc.data_size = (uint32_t)bytes;
	im->dsc.data = im->px;
	im->next = images;
	images = im;
	return im;
}

const lv_image_dsc_t *icon7_image_group(enum icon7_group group, const char *id,
        const char *const *keys, unsigned nkeys, unsigned max, bool *mono) {
	const char *current = id;
	for (unsigned depth = 0; current && current[0] && depth < 32; depth++) {
		struct ui_pack *p = open_for(group, current);
		if (!p)
			break;
		for (unsigned i = 0; i < nkeys; i++) {
			if (!keys[i])
				continue;
			const struct ui_pack_item *it =
			        ui_pack_find(p, keys[i], max ? max : UINT32_MAX);
			if (!it)
				continue;
			struct icon7_image *im = load_image(group, p, it);
			if (im) {
				if (mono)
					*mono = im->mono;
				return &im->dsc;
			}
		}
		struct icon7_meta *m = meta_of(group, current);
		if (!m || !m->fallback[0] || !strcmp(m->fallback, current) ||
		        ui_pack_builtin(m->fallback))
			break;
		current = m->fallback;
	}
	return NULL;
}

const lv_image_dsc_t *icon7_image(const char *id, const char *const *keys, unsigned nkeys,
        unsigned max, bool *mono) {
	return icon7_image_group(ICON7_APPS, id, keys, nkeys, max, mono);
}

bool icon7_animation_group(enum icon7_group group, const char *id, const char *const *keys,
        unsigned nkeys, unsigned max, struct icon7_animation *out) {
	if (!out)
		return false;
	memset(out, 0, sizeof(*out));
	const char *current = id;
	for (unsigned depth = 0; current && current[0] && depth < 32; depth++) {
		struct ui_pack *p = open_for(group, current);
		if (!p)
			break;
		for (unsigned i = 0; i < nkeys; i++) {
			if (!keys[i])
				continue;
			const struct ui_pack_item *it =
			        ui_pack_find_frames(p, keys[i], max ? max : UINT32_MAX);
			if (!it || it->frames < 2 || it->frames > UI_ICON7_FRAMES_MAX)
				continue;
			size_t first = (size_t)(it - p->items);
			unsigned count = it->frames;
			if (first + count > p->n)
				continue;
			bool ok = true;
			for (unsigned frame = 0; frame < count; frame++) {
				const struct ui_pack_item *f = &p->items[first + frame];
				if (f->frame != frame + 1 || f->size != it->size) {
					ok = false;
					break;
				}
				struct icon7_image *im = load_image(group, p, f);
				if (!im) {
					ok = false;
					break;
				}
				out->frames[frame] = &im->dsc;
			}
			if (ok) {
				out->count = count;
				out->fps = it->fps;
				out->mono = p->mono;
				return true;
			}
			memset(out, 0, sizeof(*out));
		}
		/* A still is the icon itself: the fallback pack's animation is not used. */
		bool still = false;
		for (unsigned i = 0; i < nkeys && !still; i++)
			if (keys[i] && ui_pack_find(p, keys[i], max ? max : UINT32_MAX))
				still = true;
		if (still)
			break;
		struct icon7_meta *m = meta_of(group, current);
		if (!m || !m->fallback[0] || !strcmp(m->fallback, current) ||
		        ui_pack_builtin(m->fallback))
			break;
		current = m->fallback;
	}
	return false;
}

bool icon7_animation(const char *id, const char *const *keys, unsigned nkeys, unsigned max,
        struct icon7_animation *out) {
	return icon7_animation_group(ICON7_APPS, id, keys, nkeys, max, out);
}

static int copy_file(const char *from, const char *to) {
	int in = open(from, O_RDONLY);
	if (in < 0)
		return -errno;
	int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (out < 0) {
		int ret = -errno;
		close(in);
		return ret;
	}
	uint8_t buf[ICON7_STEP];
	int ret = 0;
	for (;;) {
		ssize_t n = read(in, buf, sizeof(buf));
		if (n < 0) {
			if (errno == EINTR)
				continue;
			ret = -errno;
			break;
		}
		if (!n)
			break;
		size_t done = 0;
		while (done < (size_t)n) {
			ssize_t w = write(out, buf + done, (size_t)n - done);
			if (w < 0) {
				if (errno == EINTR)
					continue;
				ret = -errno;
				break;
			}
			if (!w) {
				ret = -EIO;
				break;
			}
			done += (size_t)w;
		}
		if (ret)
			break;
	}
	if (close(out) && !ret)
		ret = -errno;
	close(in);
	return ret;
}

int icon7_install_group(enum icon7_group group, const char *path) {
	if (!path || !*path || (unsigned)group >= ICON7_GROUPS)
		return -EINVAL;
	struct ui_pack *src = NULL;
	int ret = ui_pack_open(path, &src);
	if (ret)
		return ret;
	if (src->info.group != group ||
	        (group == ICON7_APPS && !strncmp(src->info.id, "el89.", 5))) {
		ui_pack_close(src);
		return -EINVAL;
	}
	if (default_id(src->info.id)) {
		ui_pack_close(src);
		return -EPERM;
	}
	ensure_loaded();
	if (src->info.fallback[0] && !ui_pack_builtin(src->info.fallback)) {
		const char *cur = src->info.fallback;
		int ret = 0;
		bool ok = false;
		for (unsigned depth = 0; depth < 32; depth++) {
			if (!strcmp(cur, src->info.id)) {
				ret = -ELOOP;
				break;
			}
			struct icon7_meta *m = meta_of(group, cur);
			if (!m) {
				ret = -ENOENT;
				break;
			}
			if (!m->fallback[0] || ui_pack_builtin(m->fallback)) {
				ok = true;
				break;
			}
			cur = m->fallback;
		}
		if (!ret && !ok)
			ret = -ELOOP;
		if (ret) {
			ui_pack_close(src);
			return ret;
		}
	}
	for (unsigned i = 0; i < meta_count; i++) {
		if (metas[i].group != group && !strcmp(metas[i].id, src->info.id)) {
			ui_pack_close(src);
			return -EEXIST;
		}
	}
	char dest[ICON7_PATH_LEN];
	int n = snprintf(dest, sizeof(dest), "%s/%s%s", ICON7_DIR, src->info.id, ICON7_EXT);
	if (n < 0 || (size_t)n >= sizeof(dest)) {
		ui_pack_close(src);
		return -ENAMETOOLONG;
	}
	if (strcmp(path, dest)) {
		if (mkdir(ICON7_DIR, 0755) && errno != EEXIST) {
			ret = -errno;
			ui_pack_close(src);
			return ret;
		}
		close_opened();
		ret = copy_file(path, ICON7_TMP);
		if (!ret) {
			struct ui_pack *check = NULL;
			ret = ui_pack_open(ICON7_TMP, &check);
			if (!ret) {
				if (check->info.group != group ||
				        strcmp(check->info.id, src->info.id))
					ret = -EBADMSG;
				ui_pack_close(check);
			}
		}
		if (!ret)
			ret = replace_file(ICON7_TMP, dest);
		if (ret)
			unlink(ICON7_TMP);
	}
	char id[FW89_ICON_PACK_ID_MAX];
	snprintf(id, sizeof(id), "%s", src->info.id);
	ui_pack_close(src);
	if (ret)
		return ret;
	forget_images(group, id);
	icon7_reload();
	return 0;
}

int icon7_install(const char *path) {
	return icon7_install_group(ICON7_APPS, path);
}

int icon7_remove_group(enum icon7_group group, const char *id) {
	ensure_loaded();
	struct icon7_meta *m = meta_of(group, id);
	if (!m)
		return -ENOENT;
	if (default_id(id))
		return -EPERM;
	char path[ICON7_PATH_LEN];
	snprintf(path, sizeof(path), "%s", m->path);
	if (opened && opened_group == group && !strcmp(opened_id, id))
		close_opened();
	forget_images(group, id);
	int ret = unlink(path) < 0 ? -errno : 0;
	if (!ret)
		icon7_reload();
	return ret;
}

int icon7_remove(const char *id) {
	return icon7_remove_group(ICON7_APPS, id);
}
