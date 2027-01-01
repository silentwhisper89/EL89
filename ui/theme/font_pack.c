/* SPDX-License-Identifier: MIT */
/*
 * External UI font packs (.el89font). The flat container is the icon-pack one with a font
 * magic and a whitelist of the seven TTF files the typeface knows:
 *   roboto-400/600, opensans-400/600, ubuntu-400/700, siemens.
 * Installing copies them to /data/Fonts or, when asked, /card/Fonts; the base then uses these files
 * instead of embedding the TTFs in the firmware. The built-in bitmap fonts remain the fallback.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fw89/system/legacy_fonts.h>

#include "ui/core.h"
#include "ui/font_pack.h"

#define FP_DIR        "/data/Fonts"
#define FP_CARD_DIR   "/card/Fonts"
#define FP_MAGIC      "EL89FONT"
#define FP_FORMAT     1u
#define FP_HEADER     160u
#define FP_ENTRY      64u
#define FP_MAX_FONTS  8u
#define FP_MAX_FILE   (4u * 1024u * 1024u)
#define FP_MAX_FONT   (2u * 1024u * 1024u)
#define FP_ID_LEN     32u
#define FP_NAME_LEN   96u
#define FP_VERSION_LEN 16u
#define FP_KEY_LEN    48u

struct font_key {
	const char *name;
	unsigned family;
	bool strong;
};

static const struct font_key keys[] = {
        {"roboto-400.ttf", FW89_FONT_ROBOTO, false},
        {"roboto-600.ttf", FW89_FONT_ROBOTO, true},
        {"opensans-400.ttf", FW89_FONT_OPEN_SANS, false},
        {"opensans-600.ttf", FW89_FONT_OPEN_SANS, true},
        {"siemens.ttf", FW89_FONT_SIEMENS, false},
        {"ubuntu-400.ttf", FW89_FONT_UBUNTU, false},
        {"ubuntu-700.ttf", FW89_FONT_UBUNTU, true},
};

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
	if (strncmp(id, "el89.", 5) || strlen(id) <= 5 || strlen(id) >= FP_ID_LEN)
		return false;
	for (const char *p = id + 5; *p; p++) {
		unsigned char c = (unsigned char)*p;
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
		      c == '.' || c == '_' || c == '-'))
			return false;
	}
	return true;
}

static const struct font_key *key_by_name(const char *name) {
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		if (!strcmp(keys[i].name, name))
			return &keys[i];
	return NULL;
}

const char *ui_font_file_name(unsigned family, bool strong) {
	if (family == FW89_FONT_SIEMENS)
		return "siemens.ttf";
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
		if (keys[i].family == family && keys[i].strong == strong)
			return keys[i].name;
	return NULL;
}

static bool font_present(const char *name) {
	char path[128];
	if (snprintf(path, sizeof(path), FP_DIR "/%s", name) < (int)sizeof(path) &&
	        !access(path, R_OK))
		return true;
	return snprintf(path, sizeof(path), FP_CARD_DIR "/%s", name) < (int)sizeof(path) &&
	       !access(path, R_OK);
}

bool ui_font_family_available(unsigned family) {
	if (family == FW89_FONT_DEFAULT)
		return true;
	unsigned need = 0;
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		if (keys[i].family != family)
			continue;
		need++;
		if (!font_present(keys[i].name))
			return false;
	}
	return need != 0;
}

static bool parse_header(const uint8_t *buf, unsigned *count) {
	if (memcmp(buf, FP_MAGIC, 8) || le16(buf + 8) != FP_FORMAT || le16(buf + 10) != 1)
		return false;
	const uint8_t *id = buf + 12;
	const uint8_t *name = buf + 44;
	const uint8_t *version = buf + 140;
	if (!has_nul(id, FP_ID_LEN) || !has_nul(name, FP_NAME_LEN) ||
	        !has_nul(version, FP_VERSION_LEN) || !id[0] || !name[0] || !version[0] ||
	        !valid_id((const char *)id))
		return false;
	unsigned n = le16(buf + 156);
	if (!n || n > FP_MAX_FONTS)
		return false;
	*count = n;
	return true;
}

struct font_entry {
	const uint8_t *data;
	uint32_t size;
	const struct font_key *key;
};

static bool walk_entries(const uint8_t *buf, size_t size, unsigned count,
        struct font_entry *out) {
	size_t at = FP_HEADER;
	bool seen[sizeof(keys) / sizeof(keys[0])] = {0};
	for (unsigned i = 0; i < count; i++) {
		if (at + FP_ENTRY > size)
			return false;
		const uint8_t *e = buf + at;
		if (!has_nul(e, FP_KEY_LEN) || !e[0])
			return false;
		const struct font_key *key = key_by_name((const char *)e);
		if (!key || seen[key - keys])
			return false;
		seen[key - keys] = true;
		if (le16(e + 48) || le16(e + 50) || e[52] != 1)
			return false;
		uint32_t bytes = le32(e + 56);
		if (!bytes || bytes > FP_MAX_FONT)
			return false;
		at += FP_ENTRY;
		if ((at & 3u) || bytes > size - at)
			return false;
		out[i] = (struct font_entry){buf + at, bytes, key};
		at += bytes;
		at = (at + 3u) & ~(size_t)3u;
	}
	return at <= size;
}

int ui_font_pack_install_to(const char *path, bool card) {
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
	if (st.st_size < (off_t)FP_HEADER || st.st_size > (off_t)FP_MAX_FILE) {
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
	unsigned count = 0;
	struct font_entry entries[FP_MAX_FONTS];
	if (!rc && (!parse_header(buf, &count) || !walk_entries(buf, size, count, entries)))
		rc = -EINVAL;
	if (rc) {
		free(buf);
		return rc;
	}

	const char *dir = card ? FP_CARD_DIR : FP_DIR;
	const char *other = card ? FP_DIR : FP_CARD_DIR;
	if (mkdir(dir, 0755) && errno != EEXIST) {
		free(buf);
		return -errno;
	}
	char tmps[FP_MAX_FONTS][96];
	unsigned made = 0;
	for (unsigned i = 0; i < count && !rc; i++) {
		snprintf(tmps[i], sizeof(tmps[i]), "%s/.font-%u.tmp", dir, i);
		int out = open(tmps[i], O_WRONLY | O_CREAT | O_TRUNC, 0600);
		if (out < 0) {
			rc = -errno;
			break;
		}
		made++;
		size_t done = 0;
		while (done < entries[i].size) {
			ssize_t w = write(out, entries[i].data + done, entries[i].size - done);
			if (w < 0) {
				if (errno == EINTR)
					continue;
				rc = -errno;
				break;
			}
			done += (size_t)w;
		}
		if (close(out) && !rc)
			rc = -errno;
	}
	if (!rc) {
		for (unsigned i = 0; i < count; i++) {
			char dest[128];
			if (snprintf(dest, sizeof(dest), "%s/%s", dir, entries[i].key->name) >=
			        (int)sizeof(dest) || rename(tmps[i], dest) < 0) {
				rc = -errno;
				int keep = made;
				for (unsigned j = i; j < count && j < (unsigned)keep; j++)
					unlink(tmps[j]);
				break;
			}
		}
		if (!rc) {
			for (unsigned i = 0; i < count; i++) {
				char old[128];
				if (snprintf(old, sizeof(old), "%s/%s", other, entries[i].key->name) >=
				        (int)sizeof(old))
					continue;
				(void)unlink(old);
			}
		}
	} else {
		for (unsigned i = 0; i < made; i++)
			unlink(tmps[i]);
	}
	free(buf);
	return rc;
}

int ui_font_pack_install(const char *path) {
	return ui_font_pack_install_to(path, false);
}

int el89_legacy_font_pack_install_to(const char *path, bool card) {
	return ui_font_pack_install_to(path, card);
}

int el89_legacy_font_pack_install(const char *path) {
	return ui_font_pack_install_to(path, false);
}

bool el89_legacy_font_available(unsigned family) {
	return ui_font_family_available(family);
}
