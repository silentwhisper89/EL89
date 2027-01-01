/* SPDX-License-Identifier: MIT */
/*
 * Siemens theme packs (.el89theme). A pack is a flat container like the icon/font packs:
 * a 160-byte header and records for theme.7cscheme, wallpaper, header, statusbar, softbar and
 * the three selection backgrounds. Installing extracts it to /data/Themes/<user-id>/ or, when
 * asked, /card/Themes/<user-id>/ and installs its embedded .7cscheme into the current scheme
 * store; the theme engine activates its image assets when that scheme is selected. The Settings
 * theme installer detects the EL89THEM magic and uses this path transparently for old .el89theme
 * files.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fw89/bus.h>
#include <fw89/system/theme.h>
#include <fw89/theme.h>

#include "ui/core.h"
#include "ui/scheme.h"
#include "ui/theme_pack.h"

#define TP_DIR       "/data/Themes"
#define TP_CARD_DIR  "/card/Themes"
#define TP_MAGIC     "EL89THEM"
#define TP_FORMAT    1u
#define TP_HEADER    160u
#define TP_ENTRY     64u
#define TP_MAX_FILE  (4u * 1024u * 1024u)
#define TP_ID_LEN    32u
#define TP_NAME_LEN  96u
#define TP_VERSION_LEN 16u
#define TP_KEY_LEN   48u

enum tp_format {
	TP_RGB565 = 1,
	TP_RGB565A8 = 2,
	TP_TEXT = 3,
};

struct tp_key {
	const char *key;
	const char *file;
	uint16_t w, h;
	uint8_t format;
};

static const struct tp_key keys[] = {
        {"theme.7cscheme", "theme.7cscheme", 0, 0, TP_TEXT},
        {"wallpaper", "wallpaper.rgb565", UI_SCREEN_W, UI_SCREEN_H, TP_RGB565},
        {"body", "body.rgb565", UI_SCREEN_W, UI_SCREEN_H, TP_RGB565},
        {"header", "header.rgb565", UI_SCREEN_W, UI_BAR_HEADER, TP_RGB565},
        {"statusbar", "statusbar.rgb565", UI_SCREEN_W, UI_BAR_STATUS, TP_RGB565},
        {"softbar", "softbar.rgb565", UI_SCREEN_W, UI_BAR_SOFTKEY, TP_RGB565},
        {"selection1", "selection1.rgb565a8", UI_SCREEN_W, UI_ROW_SINGLE, TP_RGB565A8},
        {"selection2", "selection2.rgb565a8", UI_SCREEN_W, UI_ROW_DOUBLE, TP_RGB565A8},
        {"selection3", "selection3.rgb565a8", UI_SCREEN_W, UI_ROW_MENU, TP_RGB565A8},
};

#define TP_KEYS (sizeof(keys) / sizeof(keys[0]))

struct asset {
	lv_image_dsc_t dsc;
	uint8_t *data;
	bool loaded;
};

static struct asset assets[UI_TP_COUNT];
static char pack_dir[160];
static unsigned loaded_assets;
static bool selection_text_valid[3];
static lv_color_t selection_text_color[3];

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

static bool valid_pack_id(const char *id) {
	if (strncmp(id, "el89.", 5) || strlen(id) <= 5 || strlen(id) >= TP_ID_LEN)
		return false;
	for (const char *p = id + 5; *p; p++) {
		unsigned char c = (unsigned char)*p;
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
		      c == '.' || c == '_' || c == '-'))
			return false;
	}
	return true;
}

static const struct tp_key *key_by_name(const uint8_t *key) {
	for (unsigned i = 0; i < TP_KEYS; i++)
		if (!strcmp(keys[i].key, (const char *)key))
			return &keys[i];
	return NULL;
}

static bool parse_header(const uint8_t *buf, unsigned *count) {
	if (memcmp(buf, TP_MAGIC, 8) || le16(buf + 8) != TP_FORMAT || le16(buf + 10) != 1)
		return false;
	const uint8_t *id = buf + 12;
	const uint8_t *name = buf + 44;
	const uint8_t *version = buf + 140;
	if (!has_nul(id, TP_ID_LEN) || !has_nul(name, TP_NAME_LEN) ||
	        !has_nul(version, TP_VERSION_LEN) || !id[0] || !name[0] || !version[0] ||
	        !valid_pack_id((const char *)id))
		return false;
	unsigned n = le16(buf + 156);
	if (!n || n > TP_KEYS)
		return false;
	*count = n;
	return true;
}

struct tp_entry {
	const uint8_t *data;
	uint32_t size;
	const struct tp_key *key;
};

static bool walk_entries(const uint8_t *buf, size_t size, unsigned count,
        struct tp_entry *out) {
	size_t at = TP_HEADER;
	bool seen[TP_KEYS] = {0};
	bool have_text = false;
	for (unsigned i = 0; i < count; i++) {
		if (at + TP_ENTRY > size)
			return false;
		const uint8_t *e = buf + at;
		if (!has_nul(e, TP_KEY_LEN) || !e[0])
			return false;
		const struct tp_key *key = key_by_name(e);
		if (!key || seen[key - keys])
			return false;
		seen[key - keys] = true;
		unsigned w = le16(e + 48), h = le16(e + 50);
		uint8_t format = e[52];
		uint32_t bytes = le32(e + 56);
		if (w != key->w || h != key->h || format != key->format)
			return false;
		if (format == TP_TEXT) {
			if (bytes < 2 || bytes > 64u * 1024u)
				return false;
			have_text = true;
		} else {
			size_t per = format == TP_RGB565 ? 2u : 3u;
			if (bytes != (uint32_t)w * h * per)
				return false;
		}
		at += TP_ENTRY;
		if ((at & 3u) || bytes > size - at)
			return false;
		out[i] = (struct tp_entry){buf + at, bytes, key};
		at += bytes;
		at = (at + 3u) & ~(size_t)3u;
	}
	return have_text && at <= size;
}

static void clear_assets(void) {
	for (unsigned i = 0; i < UI_TP_COUNT; i++) {
		free(assets[i].data);
		memset(&assets[i], 0, sizeof(assets[i]));
	}
	pack_dir[0] = 0;
	loaded_assets = 0;
	memset(selection_text_valid, 0, sizeof(selection_text_valid));
}

static int read_file(const char *path, uint8_t *data, size_t size) {
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	struct stat st;
	if (fstat(fd, &st) < 0) {
		int rc = -errno;
		close(fd);
		return rc;
	}
	if (st.st_size < 0 || (size_t)st.st_size != size) {
		close(fd);
		return -EINVAL;
	}
	size_t got = 0;
	while (got < size) {
		ssize_t r = read(fd, data + got, size - got);
		if (r < 0) {
			if (errno == EINTR)
				continue;
			int rc = -errno;
			close(fd);
			return rc;
		}
		if (!r) {
			close(fd);
			return -EIO;
		}
		got += (size_t)r;
	}
	close(fd);
	return 0;
}

static int load_asset(enum ui_theme_pack_image which, const char *file, unsigned w,
        unsigned h, bool alpha) {
	char path[192];
	if (snprintf(path, sizeof(path), "%s/%s", pack_dir, file) >= (int)sizeof(path))
		return -ENAMETOOLONG;
	size_t pixels = (size_t)w * h;
	size_t bytes = pixels * (alpha ? 3u : 2u);
	uint8_t *data = malloc(bytes);
	if (!data)
		return -ENOMEM;
	int rc = read_file(path, data, bytes);
	if (rc) {
		free(data);
		return rc;
	}
	struct asset *a = &assets[which];
	a->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
	a->dsc.header.cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565;
	a->dsc.header.w = w;
	a->dsc.header.h = h;
	a->dsc.header.stride = w * 2u;
	a->dsc.data_size = (uint32_t)bytes;
	a->dsc.data = data;
	a->data = data;
	a->loaded = true;
	loaded_assets++;
	return 0;
}

static void rgb565_parts(uint16_t v, unsigned *r, unsigned *g, unsigned *b) {
	*r = ((v >> 11) & 31u) * 255u / 31u;
	*g = ((v >> 5) & 63u) * 255u / 63u;
	*b = (v & 31u) * 255u / 31u;
}

static void body_mean(const struct asset *a, unsigned rgb[3]) {
	if (!a || !a->loaded) {
		rgb[0] = rgb[1] = rgb[2] = 128;
		return;
	}
	unsigned n = a->dsc.header.w * a->dsc.header.h;
	uint32_t sr = 0, sg = 0, sb = 0;
	for (unsigned i = 0; i < n; i++) {
		unsigned r, g, b;
		rgb565_parts(le16(a->data + i * 2), &r, &g, &b);
		sr += r; sg += g; sb += b;
	}
	rgb[0] = sr / n; rgb[1] = sg / n; rgb[2] = sb / n;
}

static void selection_mean(const struct asset *a, const unsigned base[3],
        unsigned rgb[3]) {
	unsigned n = a->dsc.header.w * a->dsc.header.h;
	uint32_t sr = 0, sg = 0, sb = 0;
	const uint8_t *alpha = a->data + n * 2u;
	for (unsigned i = 0; i < n; i++) {
		unsigned r, g, b;
		rgb565_parts(le16(a->data + i * 2), &r, &g, &b);
		unsigned a8 = alpha[i];
		r = (r * a8 + base[0] * (255u - a8)) / 255u;
		g = (g * a8 + base[1] * (255u - a8)) / 255u;
		b = (b * a8 + base[2] * (255u - a8)) / 255u;
		sr += r; sg += g; sb += b;
	}
	rgb[0] = sr / n; rgb[1] = sg / n; rgb[2] = sb / n;
}

static unsigned selection_index(int32_t height) {
	if (height <= UI_ROW_SINGLE + 2)
		return 0;
	if (height <= UI_ROW_DOUBLE + 2)
		return 1;
	return 2;
}

static void compute_selection_text(void) {
	unsigned base[3];
	body_mean(&assets[UI_TP_BODY], base);
	for (unsigned i = 0; i < 3; i++) {
		const struct asset *a = &assets[UI_TP_SELECTION1 + i];
		selection_text_valid[i] = false;
		if (!a->loaded)
			continue;
		unsigned rgb[3];
		selection_mean(a, base, rgb);
		uint32_t luma = rgb[0] * 299u + rgb[1] * 587u + rgb[2] * 114u;
		selection_text_color[i] = lv_color_hex(luma > 128000u ? 0x000000 : 0xFFFFFF);
		selection_text_valid[i] = true;
	}
}

void ui_theme_pack_activate(const char *scheme_path) {
	clear_assets();
	if (!scheme_path || !*scheme_path)
		return;
	const char *slash = strrchr(scheme_path, '/');
	if (!slash || strcmp(slash + 1, "theme.7cscheme"))
		return;
	size_t n = (size_t)(slash - scheme_path);
	if (!n || n >= sizeof(pack_dir))
		return;
	memcpy(pack_dir, scheme_path, n);
	pack_dir[n] = 0;

	load_asset(UI_TP_WALLPAPER, "wallpaper.rgb565", UI_SCREEN_W, UI_SCREEN_H, false);
	load_asset(UI_TP_BODY, "body.rgb565", UI_SCREEN_W, UI_SCREEN_H, false);
	load_asset(UI_TP_HEADER, "header.rgb565", UI_SCREEN_W, UI_BAR_HEADER, false);
	load_asset(UI_TP_STATUS, "statusbar.rgb565", UI_SCREEN_W, UI_BAR_STATUS, false);
	load_asset(UI_TP_SOFTKEY, "softbar.rgb565", UI_SCREEN_W, UI_BAR_SOFTKEY, false);
	load_asset(UI_TP_SELECTION1, "selection1.rgb565a8", UI_SCREEN_W, UI_ROW_SINGLE, true);
	load_asset(UI_TP_SELECTION2, "selection2.rgb565a8", UI_SCREEN_W, UI_ROW_DOUBLE, true);
	load_asset(UI_TP_SELECTION3, "selection3.rgb565a8", UI_SCREEN_W, UI_ROW_MENU, true);
	compute_selection_text();
}

bool ui_theme_pack_active(void) {
	return loaded_assets != 0;
}

const lv_image_dsc_t *ui_theme_pack_image(enum ui_theme_pack_image which) {
	return which < UI_TP_COUNT && assets[which].loaded ? &assets[which].dsc : NULL;
}

const lv_image_dsc_t *ui_theme_pack_wallpaper(void) {
	return ui_theme_pack_image(UI_TP_WALLPAPER);
}

const lv_image_dsc_t *ui_theme_pack_selection(int32_t height) {
	return ui_theme_pack_image(UI_TP_SELECTION1 + selection_index(height));
}

bool ui_theme_pack_selection_text(int32_t height, lv_color_t *out) {
	unsigned i = selection_index(height);
	if (!selection_text_valid[i])
		return false;
	if (out)
		*out = selection_text_color[i];
	return true;
}

static int write_file(const char *path, const uint8_t *data, size_t size) {
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return -errno;
	size_t done = 0;
	int rc = 0;
	while (done < size) {
		ssize_t w = write(fd, data + done, size - done);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			rc = -errno;
			break;
		}
		done += (size_t)w;
	}
	if (close(fd) && !rc)
		rc = -errno;
	return rc;
}

int ui_theme_pack_remove_path(const char *path) {
	if (!path || !*path)
		return -EINVAL;
	struct stat st;
	if (stat(path, &st) < 0)
		return -errno;
	if (!S_ISDIR(st.st_mode))
		return unlink(path) < 0 ? -errno : 0;
	DIR *d = opendir(path);
	if (!d)
		return -errno;
	struct dirent *e;
	int rc = 0;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		char child[192];
		int n = snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
		if (n < 0 || (size_t)n >= sizeof(child)) {
			if (!rc)
				rc = -ENAMETOOLONG;
			continue;
		}
		int sub = ui_theme_pack_remove_path(child);
		if (sub && !rc)
			rc = sub;
	}
	closedir(d);
	if (!rc && rmdir(path) < 0)
		rc = -errno;
	return rc;
}

static int pack_scheme_info(const struct tp_entry *text, struct fw89_theme_info *info) {
	struct ui_scheme *s = malloc(sizeof(*s));
	char *json = malloc(text->size + 1);
	int rc = -ENOMEM;
	if (s && json) {
		memcpy(json, text->data, text->size);
		json[text->size] = 0;
		rc = ui_scheme_parse(json, text->size, s);
		if (!rc && info)
			*info = s->info;
	}
	free(s);
	free(json);
	return rc;
}

static int pack_magic(const char *path, bool *is_pack) {
	*is_pack = false;
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	char magic[8];
	ssize_t n = read(fd, magic, sizeof(magic));
	int rc = 0;
	if (n < 0)
		rc = -errno;
	else if (n == (ssize_t)sizeof(magic) && !memcmp(magic, TP_MAGIC, sizeof(magic)))
		*is_pack = true;
	close(fd);
	return rc;
}

static int read_pack_file(const char *path, uint8_t **out, size_t *size_out) {
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	struct stat st;
	int rc = 0;
	if (fstat(fd, &st) < 0)
		rc = -errno;
	else if (st.st_size < (off_t)TP_HEADER || st.st_size > (off_t)TP_MAX_FILE)
		rc = -EINVAL;
	uint8_t *buf = NULL;
	size_t size = rc ? 0 : (size_t)st.st_size;
	if (!rc) {
		buf = malloc(size);
		if (!buf)
			rc = -ENOMEM;
	}
	size_t got = 0;
	while (!rc && got < size) {
		ssize_t n = read(fd, buf + got, size - got);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			rc = -errno;
		} else if (!n) {
			rc = -EIO;
		} else {
			got += (size_t)n;
		}
	}
	close(fd);
	if (rc) {
		free(buf);
		return rc;
	}
	*out = buf;
	*size_out = size;
	return 0;
}

static int parse_pack(const uint8_t *buf, size_t size, struct tp_entry *entries,
        const struct tp_entry **text) {
	unsigned count = 0;
	if (!parse_header(buf, &count) || !walk_entries(buf, size, count, entries))
		return -EINVAL;
	for (unsigned i = 0; i < count; i++)
		if (entries[i].key->format == TP_TEXT) {
			*text = &entries[i];
			return 0;
		}
	return -EINVAL;
}

static int install_pack(const char *path, bool card, char *id_out, size_t id_out_len) {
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
	if (st.st_size < (off_t)TP_HEADER || st.st_size > (off_t)TP_MAX_FILE) {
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
	struct tp_entry entries[TP_KEYS];
	if (!rc && (!parse_header(buf, &count) || !walk_entries(buf, size, count, entries)))
		rc = -EINVAL;
	const struct tp_entry *text = NULL;
	if (!rc) {
		for (unsigned i = 0; i < count; i++)
			if (entries[i].key->format == TP_TEXT)
				text = &entries[i];
		if (!text)
			rc = -EINVAL;
	}
	if (rc) {
		free(buf);
		return rc;
	}

	struct fw89_theme_info info;
	rc = pack_scheme_info(text, &info);
	if (rc) {
		free(buf);
		return rc;
	}
	char id[FW89_THEME_ID_MAX];
	memcpy(id, info.id, sizeof(id));
	if (strncmp(id, "user.", 5) || !id[5]) {
		free(buf);
		return -EINVAL;
	}
	if (id_out && id_out_len)
		snprintf(id_out, id_out_len, "%s", id);
	const char *dir = card ? TP_CARD_DIR : TP_DIR;
	if (mkdir(dir, 0755) && errno != EEXIST) {
		free(buf);
		return -errno;
	}
	char dest[128];
	if (snprintf(dest, sizeof(dest), "%s/%s", dir, id) >= (int)sizeof(dest)) {
		free(buf);
		return -ENAMETOOLONG;
	}
	if (mkdir(dest, 0755) && errno != EEXIST) {
		rc = -errno;
		free(buf);
		return rc;
	}
	for (unsigned i = 0; i < TP_KEYS; i++) {
		char old[192];
		snprintf(old, sizeof(old), "%s/%s", dest, keys[i].file);
		unlink(old);
	}
	for (unsigned i = 0; i < count && !rc; i++) {
		char out[192];
		snprintf(out, sizeof(out), "%s/%s", dest, entries[i].key->file);
		rc = write_file(out, entries[i].data, entries[i].size);
	}
	if (!rc) {
		char other[128];
		const char *other_dir = card ? TP_DIR : TP_CARD_DIR;
		int n = snprintf(other, sizeof(other), "%s/%s", other_dir, id);
		if (n > 0 && (size_t)n < sizeof(other))
			(void)ui_theme_pack_remove_path(other);
	}
	free(buf);
	return rc;
}

int ui_theme_pack_file_info(const char *path, struct fw89_theme_info *info, bool *handled) {
	*handled = false;
	bool is_pack = false;
	int rc = pack_magic(path, &is_pack);
	if (rc)
		return rc;
	if (!is_pack)
		return 0;
	*handled = true;
	uint8_t *buf = NULL;
	size_t size = 0;
	rc = read_pack_file(path, &buf, &size);
	if (rc)
		return rc;
	struct tp_entry entries[TP_KEYS];
	const struct tp_entry *text = NULL;
	rc = parse_pack(buf, size, entries, &text);
	if (!rc)
		rc = pack_scheme_info(text, info);
	free(buf);
	return rc;
}

int ui_theme_pack_install_to(const char *path, bool card, bool *handled) {
	*handled = false;
	bool is_pack = false;
	int rc = pack_magic(path, &is_pack);
	if (rc)
		return rc;
	if (!is_pack)
		return 0;
	*handled = true;
	char id[FW89_THEME_ID_MAX] = {0};
	rc = install_pack(path, card, id, sizeof(id));
	if (rc)
		return rc;
	char scheme[192];
	if (snprintf(scheme, sizeof(scheme), "%s/%s/theme.7cscheme", card ? TP_CARD_DIR : TP_DIR,
	            id) >= (int)sizeof(scheme))
		return -ENAMETOOLONG;
	return fw89_theme_install(scheme);
}

int ui_theme_pack_install(const char *path, bool *handled) {
	return ui_theme_pack_install_to(path, false, handled);
}

void ui_theme_pack_remove_id(const char *scheme_id) {
	if (!scheme_id || !*scheme_id)
		return;
	const char *dirs[] = {TP_DIR, TP_CARD_DIR};
	for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
		char path[192];
		if (snprintf(path, sizeof(path), "%s/%s", dirs[i], scheme_id) < (int)sizeof(path))
			(void)ui_theme_pack_remove_path(path);
	}
}

void ui_theme_pack_activate_id(const char *scheme_id) {
	if (!scheme_id || !*scheme_id) {
		ui_theme_pack_activate(NULL);
		return;
	}
	const char *dirs[] = {TP_DIR, TP_CARD_DIR};
	for (unsigned i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
		char path[192];
		if (snprintf(path, sizeof(path), "%s/%s/theme.7cscheme", dirs[i], scheme_id) >=
		            (int)sizeof(path) ||
		        access(path, R_OK))
			continue;
		ui_theme_pack_activate(path);
		return;
	}
	ui_theme_pack_activate(NULL);
}
