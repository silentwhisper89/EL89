/* SPDX-License-Identifier: MIT */
/*
 * Installed external icon packs (.el89icons). The package is a flat little-endian file:
 * a fixed 160-byte header, then one 64-byte record and one 4-byte-aligned RGB565A8 image
 * per icon. Ids are the public pack ids ("el89.<name>"); files live in /data/Icons.
 * The menu icons are the twelve main-menu slots, keyed by the same full keys the
 * built-in S40 pack uses. The file format is shared with the Windows icon-pack tool.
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
#include "ui/icon_packages.h"

#define IP_DIR         "/data/Icons"
#define IP_EXT         ".el89icons"
#define IP_MAGIC       "EL89ICON"
#define IP_FORMAT      1u
#define IP_KIND_MENU   1u
#define IP_HEADER      160u
#define IP_ENTRY       64u
#define IP_MAX_ICONS   64u
#define IP_MAX_FILE    (512u * 1024u)
#define IP_MAX_PACKS   16u
#define IP_ID_LEN      32u
#define IP_NAME_LEN    96u
#define IP_VERSION_LEN 16u
#define IP_KEY_LEN     48u

struct pack_meta {
	char id[IP_ID_LEN];
	char name[IP_NAME_LEN];
	char version[IP_VERSION_LEN];
	char path[128];
};

struct cache_entry {
	char key[IP_KEY_LEN];
	uint16_t w, h;
	lv_image_dsc_t dsc;
};

static struct pack_meta packs[IP_MAX_PACKS];
static unsigned pack_count;
static bool loaded;

static struct cache_entry cache[IP_MAX_ICONS];
static unsigned cache_count;
static uint8_t *cache_data;
static char cache_id[IP_ID_LEN];

static uint16_t le16(const uint8_t *p) {
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t le32(const uint8_t *p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool has_nul(const uint8_t *p, size_t n) {
	return memchr(p, 0, n) != NULL;
}

static bool valid_id(const char *id) {
	if (strncmp(id, "el89.", 5) || strlen(id) <= 5 || strlen(id) >= IP_ID_LEN)
		return false;
	for (const char *p = id + 5; *p; p++) {
		unsigned char c = (unsigned char)*p;
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
		      c == '.' || c == '_' || c == '-'))
			return false;
	}
	return true;
}

static bool parse_header(const uint8_t *buf, struct pack_meta *out) {
	if (memcmp(buf, IP_MAGIC, 8) || le16(buf + 8) != IP_FORMAT ||
	        le16(buf + 10) != IP_KIND_MENU)
		return false;
	const uint8_t *id = buf + 12;
	const uint8_t *name = buf + 44;
	const uint8_t *version = buf + 140;
	if (!has_nul(id, IP_ID_LEN) || !has_nul(name, IP_NAME_LEN) ||
	        !has_nul(version, IP_VERSION_LEN) || !id[0] || !name[0] || !version[0] ||
	        !valid_id((const char *)id))
		return false;
	unsigned count = le16(buf + 156);
	if (!count || count > IP_MAX_ICONS)
		return false;
	memset(out, 0, sizeof(*out));
	snprintf(out->id, sizeof(out->id), "%s", (const char *)id);
	snprintf(out->name, sizeof(out->name), "%s", (const char *)name);
	snprintf(out->version, sizeof(out->version), "%s", (const char *)version);
	return true;
}

static bool valid_key(const uint8_t *key) {
	return has_nul(key, IP_KEY_LEN) && key[0];
}

/* Walks the entry headers and checks that each RGB565A8 image fits and is 4-byte aligned. */
static bool walk_entries(const uint8_t *buf, size_t size, unsigned count) {
	size_t at = IP_HEADER;
	for (unsigned i = 0; i < count; i++) {
		if (at + IP_ENTRY > size)
			return false;
		const uint8_t *e = buf + at;
		unsigned w = le16(e + 48);
		unsigned h = le16(e + 50);
		unsigned format = e[52];
		uint32_t bytes = le32(e + 56);
		if (!valid_key(e) || !w || !h || w > 256 || h > 256 ||
		        format != 1 || bytes != (uint32_t)w * h * 3u)
			return false;
		at += IP_ENTRY;
		if ((at & 3u) || bytes > size - at)
			return false;
		at += bytes;
		at = (at + 3u) & ~(size_t)3u;
	}
	return at <= size;
}

static void cache_unload(void) {
	free(cache_data);
	cache_data = NULL;
	cache_count = 0;
	cache_id[0] = 0;
}

static bool add_meta(const struct pack_meta *meta) {
	if (pack_count >= IP_MAX_PACKS)
		return false;
	for (unsigned i = 0; i < pack_count; i++)
		if (!strcmp(packs[i].id, meta->id))
			return false;
	packs[pack_count++] = *meta;
	return true;
}

static void scan_dir(void) {
	DIR *d = opendir(IP_DIR);
	if (!d)
		return;
	struct dirent *e;
	while ((e = readdir(d))) {
		const char *name = e->d_name;
		if (name[0] == '.')
			continue;
		size_t n = strlen(name);
		size_t ext = strlen(IP_EXT);
		if (n <= ext || strcmp(name + n - ext, IP_EXT))
			continue;
		char path[128];
		int len = snprintf(path, sizeof(path), "%s/%s", IP_DIR, name);
		if (len < 0 || (size_t)len >= sizeof(path))
			continue;
		int fd = open(path, O_RDONLY);
		if (fd < 0)
			continue;
		uint8_t header[IP_HEADER];
		size_t got = 0;
		int rc = 0;
		while (got < sizeof(header)) {
			ssize_t r = read(fd, header + got, sizeof(header) - got);
			if (r < 0) {
				if (errno == EINTR)
					continue;
				rc = -1;
				break;
			}
			if (!r)
				break;
			got += (size_t)r;
		}
		close(fd);
		if (rc || got != sizeof(header))
			continue;
		struct pack_meta meta;
		if (!parse_header(header, &meta))
			continue;
		snprintf(meta.path, sizeof(meta.path), "%s", path);
		add_meta(&meta);
	}
	closedir(d);
}

static void ensure_loaded(void) {
	if (loaded)
		return;
	loaded = true;
	pack_count = 0;
	scan_dir();
}

static int cache_load(const char *id) {
	if (cache_id[0] && !strcmp(cache_id, id))
		return 0;
	cache_unload();
	const struct pack_meta *meta = NULL;
	for (unsigned i = 0; i < pack_count; i++)
		if (!strcmp(packs[i].id, id)) {
			meta = &packs[i];
			break;
		}
	if (!meta)
		return -ENOENT;
	int fd = open(meta->path, O_RDONLY);
	if (fd < 0)
		return -errno;
	struct stat st;
	if (fstat(fd, &st) < 0) {
		int rc = -errno;
		close(fd);
		return rc;
	}
	if (st.st_size < (off_t)IP_HEADER || st.st_size > (off_t)IP_MAX_FILE) {
		close(fd);
		return -E2BIG;
	}
	size_t size = (size_t)st.st_size;
	uint8_t *buf = malloc(size);
	if (!buf) {
		close(fd);
		return -ENOMEM;
	}
	size_t got = 0;
	int rc = 0;
	while (got < size) {
		ssize_t r = read(fd, buf + got, size - got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			rc = -errno;
			break;
		}
		if (!r) {
			rc = -EIO;
			break;
		}
		got += (size_t)r;
	}
	close(fd);
	struct pack_meta parsed;
	if (!rc && (!parse_header(buf, &parsed) || strcmp(parsed.id, id) ||
	           !walk_entries(buf, size, le16(buf + 156))))
		rc = -EINVAL;
	if (rc) {
		free(buf);
		return rc;
	}
	unsigned count = le16(buf + 156);
	size_t at = IP_HEADER;
	for (unsigned i = 0; i < count; i++) {
		const uint8_t *e = buf + at;
		unsigned w = le16(e + 48), h = le16(e + 50);
		uint32_t bytes = le32(e + 56);
		at += IP_ENTRY;
		struct cache_entry *c = &cache[cache_count++];
		memset(c, 0, sizeof(*c));
		snprintf(c->key, sizeof(c->key), "%s", (const char *)(e + 0));
		c->w = (uint16_t)w;
		c->h = (uint16_t)h;
		c->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
		c->dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
		c->dsc.header.w = w;
		c->dsc.header.h = h;
		c->dsc.header.stride = w * 2u;
		c->dsc.data_size = bytes;
		c->dsc.data = buf + at;
		at += bytes;
		at = (at + 3u) & ~(size_t)3u;
	}
	cache_data = buf;
	snprintf(cache_id, sizeof(cache_id), "%s", id);
	return 0;
}

void ui_icon_packs_load(void) {
	cache_unload();
	loaded = false;
	pack_count = 0;
	ensure_loaded();
}

unsigned ui_icon_packs_count(void) {
	ensure_loaded();
	return pack_count;
}

bool ui_icon_packs_at(unsigned row, struct fw89_icon_theme *out) {
	ensure_loaded();
	if (row >= pack_count || !out)
		return false;
	memset(out, 0, sizeof(*out));
	snprintf(out->id, sizeof(out->id), "%s", packs[row].id);
	snprintf(out->name, sizeof(out->name), "%s", packs[row].name);
	snprintf(out->version, sizeof(out->version), "%s", packs[row].version);
	out->installed = true;
	return true;
}

bool ui_icon_packs_exists(const char *id) {
	ensure_loaded();
	if (!id)
		return false;
	for (unsigned i = 0; i < pack_count; i++)
		if (!strcmp(packs[i].id, id))
			return true;
	return false;
}

int ui_icon_packs_preload(const char *id) {
	ensure_loaded();
	if (!ui_icon_packs_exists(id))
		return -ENOENT;
	return cache_load(id);
}

const lv_image_dsc_t *ui_icon_packs_image(const char *id, const char *key, unsigned size) {
	if (!id || !key)
		return NULL;
	ensure_loaded();
	if (!ui_icon_packs_exists(id))
		return NULL;
	int rc = cache_load(id);
	if (rc)
		return NULL;
	for (unsigned i = 0; i < cache_count; i++)
		if (cache[i].w == size && !strcmp(cache[i].key, key))
			return &cache[i].dsc;
	return NULL;
}

int ui_icon_packs_install(const char *path) {
	if (!path || !*path)
		return -EINVAL;
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	struct stat st;
	if (fstat(fd, &st) < 0) {
		int rc = -errno;
		close(fd);
		return rc;
	}
	if (st.st_size < (off_t)IP_HEADER || st.st_size > (off_t)IP_MAX_FILE) {
		close(fd);
		return -E2BIG;
	}
	size_t size = (size_t)st.st_size;
	uint8_t *buf = malloc(size);
	if (!buf) {
		close(fd);
		return -ENOMEM;
	}
	size_t got = 0;
	int rc = 0;
	while (got < size) {
		ssize_t r = read(fd, buf + got, size - got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			rc = -errno;
			break;
		}
		if (!r) {
			rc = -EIO;
			break;
		}
		got += (size_t)r;
	}
	close(fd);
	struct pack_meta meta;
	if (!rc && (!parse_header(buf, &meta) ||
	           !walk_entries(buf, size, le16(buf + 156))))
		rc = -EINVAL;
	if (rc) {
		free(buf);
		return rc;
	}
	char dest[128];
	int n = snprintf(dest, sizeof(dest), "%s/%s" IP_EXT, IP_DIR, meta.id);
	if (n < 0 || (size_t)n >= sizeof(dest)) {
		free(buf);
		return -ENAMETOOLONG;
	}
	if (strcmp(path, dest)) {
		mkdir(IP_DIR, 0755);
		const char *tmp = IP_DIR "/.el89icon.tmp";
		int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
		if (out < 0)
			rc = -errno;
		else {
			size_t done = 0;
			while (!rc && done < size) {
				ssize_t w = write(out, buf + done, size - done);
				if (w < 0) {
					if (errno == EINTR)
						continue;
					rc = -errno;
				} else {
					done += (size_t)w;
				}
			}
			if (close(out) && !rc)
				rc = -errno;
			if (!rc && rename(tmp, dest) < 0)
				rc = -errno;
			if (rc)
				unlink(tmp);
		}
	}
	free(buf);
	if (rc)
		return rc;
	ui_icon_packs_load();
	return 0;
}

int ui_icon_packs_remove(const char *id) {
	ensure_loaded();
	if (!id)
		return -EINVAL;
	for (unsigned i = 0; i < pack_count; i++)
		if (!strcmp(packs[i].id, id)) {
			int rc = unlink(packs[i].path) < 0 ? -errno : 0;
			if (!rc)
				ui_icon_packs_load();
			return rc;
		}
	return -ENOENT;
}
