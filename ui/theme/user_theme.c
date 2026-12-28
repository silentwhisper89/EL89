/* SPDX-License-Identifier: MIT */
/*
 * User colour schemes: the old 7cmOS .7cscheme files. A file is found on the memory card or
 * in the shared download folder, inherits a built-in scheme and overrides semantic tokens.
 * The generated token table (doc/ui/themes/tokens.json) resolves every token through the
 * 7cmOS fallbacks, with the four early-look tokens falling back to their EL89 roots; the 19
 * old roots stay in the palette and follow their associated tokens.
 */
#define UI_THEME_TABLES
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include <fw89/theme.h>
#include <fw89/system/theme.h>

#include "ui/core.h"

#define SCHEME_MAX (64u * 1024u)
#define USER_THEMES_MAX 32
#define USER_PATH_MAX 200

struct scheme_parsed {
	char id[48], name[100], version[32], inherits[64];
	char author[100], licence[64], description[240];
	bool schema, has_variant[2];
	uint32_t common[UI_C_COUNT], mode[2][UI_C_COUNT];
	uint8_t common_set[UI_C_COUNT], mode_set[2][UI_C_COUNT];
	unsigned parent;
	unsigned unknown;
	unsigned modes;
};

struct user_theme {
	char id[48], name[100], path[USER_PATH_MAX];
	char version[32], author[100], licence[64], description[240];
	uint8_t parent;
	unsigned modes, unknown, low_contrast;
};

static struct user_theme user_themes[USER_THEMES_MAX];
static unsigned user_theme_count;
static bool user_themes_loaded;

static int write_file_atomic(const char *path, const char *data, size_t size);
static unsigned scheme_low_contrast(const struct scheme_parsed *parsed);

struct jp {
	const char *s;
	size_t n, p;
};

static void jp_ws(struct jp *j) {
	while (j->p < j->n) {
		char c = j->s[j->p];
		if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
			break;
		j->p++;
	}
}

static bool jp_expect(struct jp *j, char c) {
	jp_ws(j);
	if (j->p >= j->n || j->s[j->p] != c)
		return false;
	j->p++;
	return true;
}

static int hex_digit(char c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static bool jp_hex4(struct jp *j, uint32_t *out) {
	if (j->p + 4 > j->n)
		return false;
	uint32_t v = 0;
	for (int i = 0; i < 4; i++) {
		int d = hex_digit(j->s[j->p++]);
		if (d < 0)
			return false;
		v = v << 4 | (uint32_t)d;
	}
	*out = v;
	return true;
}

static void put_byte(char *out, size_t cap, size_t *w, char c) {
	if (out && cap && *w < cap - 1)
		out[*w] = c;
	(*w)++;
}

static void put_utf8(char *out, size_t cap, size_t *w, uint32_t cp) {
	if (cp < 0x80) {
		put_byte(out, cap, w, (char)cp);
	} else if (cp < 0x800) {
		put_byte(out, cap, w, (char)(0xc0 | cp >> 6));
		put_byte(out, cap, w, (char)(0x80 | (cp & 0x3f)));
	} else if (cp < 0x10000) {
		put_byte(out, cap, w, (char)(0xe0 | cp >> 12));
		put_byte(out, cap, w, (char)(0x80 | (cp >> 6 & 0x3f)));
		put_byte(out, cap, w, (char)(0x80 | (cp & 0x3f)));
	} else {
		put_byte(out, cap, w, (char)(0xf0 | cp >> 18));
		put_byte(out, cap, w, (char)(0x80 | (cp >> 12 & 0x3f)));
		put_byte(out, cap, w, (char)(0x80 | (cp >> 6 & 0x3f)));
		put_byte(out, cap, w, (char)(0x80 | (cp & 0x3f)));
	}
}

/* Parses a JSON string. The full length is returned through len; at most cap-1 bytes are
   copied. Returns false on a syntax error. */
static bool jp_string(struct jp *j, char *out, size_t cap, size_t *len) {
	jp_ws(j);
	if (j->p >= j->n || j->s[j->p] != '"')
		return false;
	j->p++;
	size_t w = 0;
	while (j->p < j->n) {
		unsigned char c = (unsigned char)j->s[j->p++];
		if (c == '"') {
			if (out && cap)
				out[w < cap ? w : cap - 1] = 0;
			if (len)
				*len = w;
			return true;
		}
		if (c < 0x20)
			return false;
		if (c != '\\') {
			put_byte(out, cap, &w, (char)c);
			continue;
		}
		if (j->p >= j->n)
			return false;
		char e = j->s[j->p++];
		switch (e) {
		case '"': put_byte(out, cap, &w, '"'); break;
		case '\\': put_byte(out, cap, &w, '\\'); break;
		case '/': put_byte(out, cap, &w, '/'); break;
		case 'b': put_byte(out, cap, &w, '\b'); break;
		case 'f': put_byte(out, cap, &w, '\f'); break;
		case 'n': put_byte(out, cap, &w, '\n'); break;
		case 'r': put_byte(out, cap, &w, '\r'); break;
		case 't': put_byte(out, cap, &w, '\t'); break;
		case 'u': {
			uint32_t cp;
			if (!jp_hex4(j, &cp))
				return false;
			if (cp >= 0xd800 && cp <= 0xdbff) {
				if (j->p + 2 > j->n || j->s[j->p] != '\\' || j->s[j->p + 1] != 'u')
					return false;
				j->p += 2;
				uint32_t low;
				if (!jp_hex4(j, &low) || low < 0xdc00 || low > 0xdfff)
					return false;
				cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
			} else if (cp >= 0xdc00 && cp <= 0xdfff) {
				return false;
			}
			if (!cp)
				return false;
			put_utf8(out, cap, &w, cp);
			break;
		}
		default:
			return false;
		}
	}
	return false;
}

static bool jp_number(struct jp *j) {
	jp_ws(j);
	if (j->p >= j->n)
		return false;
	if (j->s[j->p] == '-')
		j->p++;
	if (j->p >= j->n)
		return false;
	if (j->s[j->p] == '0') {
		j->p++;
	} else if (j->s[j->p] >= '1' && j->s[j->p] <= '9') {
		j->p++;
		while (j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9')
			j->p++;
	} else {
		return false;
	}
	if (j->p < j->n && j->s[j->p] == '.') {
		j->p++;
		if (j->p >= j->n || j->s[j->p] < '0' || j->s[j->p] > '9')
			return false;
		while (j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9')
			j->p++;
	}
	if (j->p < j->n && (j->s[j->p] == 'e' || j->s[j->p] == 'E')) {
		j->p++;
		if (j->p < j->n && (j->s[j->p] == '+' || j->s[j->p] == '-'))
			j->p++;
		if (j->p >= j->n || j->s[j->p] < '0' || j->s[j->p] > '9')
			return false;
		while (j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9')
			j->p++;
	}
	return true;
}

static bool jp_uint(struct jp *j, unsigned *out) {
	jp_ws(j);
	if (j->p >= j->n || j->s[j->p] < '0' || j->s[j->p] > '9')
		return false;
	unsigned v = 0;
	while (j->p < j->n && j->s[j->p] >= '0' && j->s[j->p] <= '9') {
		v = v * 10 + (unsigned)(j->s[j->p++] - '0');
		if (v > 1000000)
			return false;
	}
	*out = v;
	return true;
}

static bool jp_skip_value(struct jp *j, int depth) {
	if (depth > 32)
		return false;
	jp_ws(j);
	if (j->p >= j->n)
		return false;
	char c = j->s[j->p];
	if (c == '"')
		return jp_string(j, NULL, 0, NULL);
	if (c == '{') {
		j->p++;
		if (jp_expect(j, '}'))
			return true;
		for (;;) {
			if (!jp_string(j, NULL, 0, NULL) || !jp_expect(j, ':') ||
			        !jp_skip_value(j, depth + 1))
				return false;
			if (jp_expect(j, '}'))
				return true;
			if (!jp_expect(j, ','))
				return false;
		}
	}
	if (c == '[') {
		j->p++;
		if (jp_expect(j, ']'))
			return true;
		for (;;) {
			if (!jp_skip_value(j, depth + 1))
				return false;
			if (jp_expect(j, ']'))
				return true;
			if (!jp_expect(j, ','))
				return false;
		}
	}
	if (c == 't' && j->p + 4 <= j->n && !memcmp(j->s + j->p, "true", 4)) {
		j->p += 4;
		return true;
	}
	if (c == 'f' && j->p + 5 <= j->n && !memcmp(j->s + j->p, "false", 5)) {
		j->p += 5;
		return true;
	}
	if (c == 'n' && j->p + 4 <= j->n && !memcmp(j->s + j->p, "null", 4)) {
		j->p += 4;
		return true;
	}
	return jp_number(j);
}

static int token_lookup(const char *name) {
	int lo = 0, hi = (int)(sizeof(token_names) / sizeof(token_names[0])) - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		int c = strcmp(name, token_names[mid]);
		if (!c)
			return (int)UI_C_ROOTS + mid;
		if (c < 0)
			hi = mid - 1;
		else
			lo = mid + 1;
	}
	return -1;
}

static int color_lookup(const char *name) {
	int c = token_lookup(name);
	if (c >= 0)
		return c;
	for (unsigned i = 0; i < UI_C_ROOTS; i++)
		if (!strcmp(name, root_names[i]))
			return (int)i;
	return -1;
}

static bool parse_color(const char *s, size_t len, uint32_t *out) {
	if (len != 7 && len != 9)
		return false;
	if (s[0] != '#')
		return false;
	uint32_t n = 0;
	for (size_t i = 1; i < len; i++) {
		int d = hex_digit(s[i]);
		if (d < 0)
			return false;
		n = n * 16 + (uint32_t)d;
	}
	*out = len == 7 ? 0xff000000u | n : (n >> 8) | ((n & 0xffu) << 24);
	return true;
}

static bool parse_colors(struct jp *j, uint32_t *colors, uint8_t *set, int depth, unsigned *unknown) {
	if (depth > 32 || !jp_expect(j, '{'))
		return false;
	if (jp_expect(j, '}'))
		return true;
	for (;;) {
		char key[128];
		size_t klen;
		if (!jp_string(j, key, sizeof(key), &klen) || !jp_expect(j, ':'))
			return false;
		int root = klen < sizeof(key) ? color_lookup(key) : -1;
		if (root < 0 || root >= UI_C_COUNT) {
			if (unknown)
				(*unknown)++;
			if (!jp_skip_value(j, depth + 1))
				return false;
		} else {
			char value[16];
			size_t vlen;
			uint32_t color;
			if (!jp_string(j, value, sizeof(value), &vlen) || vlen >= sizeof(value) ||
			        !parse_color(value, vlen, &color))
				return false;
			colors[root] = color;
			set[root] = 1;
		}
		if (jp_expect(j, '}'))
			return true;
		if (!jp_expect(j, ','))
			return false;
	}
}

static bool parse_variants(struct jp *j, struct scheme_parsed *out) {
	if (!jp_expect(j, '{'))
		return false;
	if (jp_expect(j, '}'))
		return true;
	for (;;) {
		char key[32];
		size_t klen;
		if (!jp_string(j, key, sizeof(key), &klen) || !jp_expect(j, ':'))
			return false;
		int mode = -1;
		if (klen < sizeof(key)) {
			if (!strcmp(key, "dark"))
				mode = 0;
			else if (!strcmp(key, "light"))
				mode = 1;
		}
		if (mode < 0) {
			if (!jp_skip_value(j, 1))
				return false;
		} else {
			if (!parse_colors(j, out->mode[mode], out->mode_set[mode], 1, &out->unknown))
				return false;
			out->has_variant[mode] = true;
		}
		if (jp_expect(j, '}'))
			return true;
		if (!jp_expect(j, ','))
			return false;
	}
}

static bool valid_id(const char *id) {
	if (strncmp(id, "user.", 5) || !id[5] || strlen(id) > 47)
		return false;
	for (const char *c = id + 5; *c; c++)
		if (!(*c >= 'a' && *c <= 'z') && !(*c >= '0' && *c <= '9') && *c != '_' &&
		        *c != '-' && *c != '.')
			return false;
	return true;
}

static int parent_scheme(const char *inherits) {
	const char *id = inherits;
	if (!id[0] || !strcmp(id, "builtin.base") || !strcmp(id, "base"))
		return 5;
	if (!strncmp(id, "builtin.", 8))
		id += 8;
	if (!strcmp(id, "fw89"))
		return 0;
	if (!strcmp(id, "mint"))
		return 1;
	if (!strcmp(id, "blue"))
		return 2;
	if (!strcmp(id, "violet"))
		return 3;
	if (!strcmp(id, "amber"))
		return 4;
	if (!strcmp(id, "nordic_mint"))
		return 5;
	if (!strcmp(id, "graphite"))
		return 6;
	if (!strcmp(id, "siemens_ice"))
		return 7;
	if (!strcmp(id, "benq_silver"))
		return 8;
	if (!strcmp(id, "walkman"))
		return 9;
	if (!strcmp(id, "nokia_ocean"))
		return 10;
	if (!strcmp(id, "amber_terminal"))
		return 11;
	if (!strcmp(id, "bordeaux"))
		return 12;
	if (!strcmp(id, "high_contrast"))
		return 13;
	return -1;
}

static int parse_scheme(const char *s, size_t n, struct scheme_parsed *out) {
	memset(out, 0, sizeof(*out));
	struct jp j = {s, n, 0};
	if (!jp_expect(&j, '{'))
		return -EINVAL;
	if (jp_expect(&j, '}'))
		return -EINVAL;
	for (;;) {
		char key[96];
		size_t klen;
		if (!jp_string(&j, key, sizeof(key), &klen) || !jp_expect(&j, ':'))
			return -EINVAL;
		bool known = klen < sizeof(key);
		if (known && !strcmp(key, "schema_version")) {
			unsigned v;
			if (!jp_uint(&j, &v))
				return -EINVAL;
			if (v != 1)
				return -EPROTONOSUPPORT;
			out->schema = true;
		} else if (known && !strcmp(key, "id")) {
			size_t vlen;
			if (!jp_string(&j, out->id, sizeof(out->id), &vlen) ||
			        vlen >= sizeof(out->id))
				return -EINVAL;
		} else if (known && !strcmp(key, "name")) {
			size_t vlen;
			if (!jp_string(&j, out->name, sizeof(out->name), &vlen) ||
			        vlen >= sizeof(out->name))
				return -EINVAL;
		} else if (known && !strcmp(key, "version")) {
			size_t vlen;
			if (!jp_string(&j, out->version, sizeof(out->version), &vlen) ||
			        vlen >= sizeof(out->version))
				return -EINVAL;
		} else if (known && !strcmp(key, "author")) {
			size_t vlen;
			if (!jp_string(&j, out->author, sizeof(out->author), &vlen) ||
			        vlen >= sizeof(out->author))
				return -EINVAL;
		} else if (known && !strcmp(key, "license")) {
			size_t vlen;
			if (!jp_string(&j, out->licence, sizeof(out->licence), &vlen) ||
			        vlen >= sizeof(out->licence))
				return -EINVAL;
		} else if (known && !strcmp(key, "description")) {
			size_t vlen;
			if (!jp_string(&j, out->description, sizeof(out->description), &vlen) ||
			        vlen >= sizeof(out->description))
				return -EINVAL;
		} else if (known && !strcmp(key, "inherits")) {
			size_t vlen;
			if (!jp_string(&j, out->inherits, sizeof(out->inherits), &vlen) ||
			        vlen >= sizeof(out->inherits))
				return -EINVAL;
		} else if (known && !strcmp(key, "common")) {
			if (!parse_colors(&j, out->common, out->common_set, 1, &out->unknown))
				return -EINVAL;
		} else if (known && !strcmp(key, "variants")) {
			if (!parse_variants(&j, out))
				return -EINVAL;
		} else if (!jp_skip_value(&j, 1)) {
			return -EINVAL;
		}
		if (jp_expect(&j, '}'))
			break;
		if (!jp_expect(&j, ','))
			return -EINVAL;
	}
	jp_ws(&j);
	if (j.p != j.n || !out->schema || !out->id[0] || !out->name[0] || !out->version[0] ||
	        (!out->has_variant[0] && !out->has_variant[1]) || !valid_id(out->id))
		return -EINVAL;
	int parent = parent_scheme(out->inherits);
	if (parent < 0)
		return -EINVAL;
	out->parent = (unsigned)parent;
	out->modes = 0;
	if (out->has_variant[0])
		out->modes |= FW89_THEME_DARK;
	if (out->has_variant[1])
		out->modes |= FW89_THEME_LIGHT;
	return 0;
}

static int parse_file(const char *path, struct scheme_parsed *out) {
	int fd = open(path, O_RDONLY);
	if (fd < 0)
		return -errno;
	char *buf = malloc(SCHEME_MAX + 1);
	if (!buf) {
		close(fd);
		return -ENOMEM;
	}
	size_t total = 0;
	int result = 0;
	for (;;) {
		ssize_t got = read(fd, buf + total, SCHEME_MAX + 1 - total);
		if (got < 0) {
			if (errno == EINTR)
				continue;
			result = -errno;
			break;
		}
		if (!got)
			break;
		total += (size_t)got;
		if (total > SCHEME_MAX) {
			result = -EFBIG;
			break;
		}
	}
	close(fd);
	if (!result)
		result = parse_scheme(buf, total, out);
	free(buf);
	return result;
}

static bool has_extension(const char *name) {
	const char *dot = strrchr(name, '.');
	return dot && !strcasecmp(dot, ".7cscheme");
}

static void add_file(const char *path) {
	if (user_theme_count >= USER_THEMES_MAX)
		return;
	struct scheme_parsed parsed;
	if (parse_file(path, &parsed))
		return;
	for (unsigned i = 0; i < user_theme_count; i++)
		if (!strcmp(user_themes[i].id, parsed.id))
			return;
	struct user_theme *t = &user_themes[user_theme_count];
	snprintf(t->id, sizeof(t->id), "%s", parsed.id);
	snprintf(t->name, sizeof(t->name), "%s", parsed.name);
	snprintf(t->version, sizeof(t->version), "%s", parsed.version);
	snprintf(t->author, sizeof(t->author), "%s", parsed.author);
	snprintf(t->licence, sizeof(t->licence), "%s", parsed.licence);
	snprintf(t->description, sizeof(t->description), "%s", parsed.description);
	snprintf(t->path, sizeof(t->path), "%s", path);
	t->parent = (uint8_t)parsed.parent;
	t->modes = parsed.modes;
	t->unknown = parsed.unknown;
	t->low_contrast = scheme_low_contrast(&parsed);
	user_theme_count++;
}

static void scan_dir(const char *dir) {
	DIR *d = opendir(dir);
	if (!d)
		return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' || !has_extension(e->d_name))
			continue;
		char path[USER_PATH_MAX];
		int n = snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (n < 0 || (size_t)n >= sizeof(path))
			continue;
		add_file(path);
	}
	closedir(d);
}

/* Theme packs are directories under /data/Themes with theme.7cscheme inside. */
static void scan_packs(const char *dir) {
	DIR *d = opendir(dir);
	if (!d)
		return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.')
			continue;
		char path[USER_PATH_MAX];
		int n = snprintf(path, sizeof(path), "%s/%s/theme.7cscheme", dir, e->d_name);
		if (n < 0 || (size_t)n >= sizeof(path))
			continue;
		struct stat st;
		if (stat(path, &st) || !S_ISREG(st.st_mode))
			continue;
		add_file(path);
	}
	closedir(d);
}

static void sort_themes(void) {
	for (unsigned i = 1; i < user_theme_count; i++) {
		struct user_theme t = user_themes[i];
		unsigned j = i;
		while (j && strcmp(user_themes[j - 1].id, t.id) > 0) {
			user_themes[j] = user_themes[j - 1];
			j--;
		}
		user_themes[j] = t;
	}
}

void ui_user_themes_load(void) {
	if (user_themes_loaded && user_theme_count)
		return;
	user_themes_loaded = true;
	user_theme_count = 0;
	/* An installed copy is the one that updates and export should use; a same-id file the user
	   left (or exported) on the card must not shadow it. */
	scan_dir("/data/Shared/Downloads");
	scan_packs("/data/Themes");
	scan_dir("/card");
	scan_packs("/card/Themes");
	sort_themes();
}

void ui_user_themes_refresh(void) {
	user_themes_loaded = false;
	user_theme_count = 0;
	ui_user_themes_load();
}

int ui_user_theme_import(const char *path) {
	if (!path || !*path)
		return -EINVAL;
	struct scheme_parsed parsed;
	int rc = parse_file(path, &parsed);
	if (rc)
		return rc;
	char dest[128];
	int n = snprintf(dest, sizeof(dest), "/data/Shared/Downloads/%s.7cscheme", parsed.id);
	if (n < 0 || (size_t)n >= sizeof(dest))
		return -ENAMETOOLONG;
	if (strcmp(path, dest)) {
		int fd = open(path, O_RDONLY);
		if (fd < 0)
			return -errno;
		char *buf = malloc(SCHEME_MAX + 1);
		if (!buf) {
			close(fd);
			return -ENOMEM;
		}
		size_t total = 0;
		rc = 0;
		for (;;) {
			ssize_t got = read(fd, buf + total, SCHEME_MAX + 1 - total);
			if (got < 0) {
				if (errno == EINTR)
					continue;
				rc = -errno;
				break;
			}
			if (!got)
				break;
			total += (size_t)got;
			if (total > SCHEME_MAX) {
				rc = -EFBIG;
				break;
			}
		}
		close(fd);
		if (!rc) {
			mkdir("/data/Shared", 0755);
			mkdir("/data/Shared/Downloads", 0755);
			rc = write_file_atomic(dest, buf, total);
		}
		free(buf);
		if (rc)
			return rc;
	}
	ui_user_themes_refresh();
	return 0;
}

int fw89_theme_user_delete(unsigned index) {
	ui_user_themes_load();
	if (index >= user_theme_count)
		return -EINVAL;
	const char *path = user_themes[index].path;
	const char *name = strrchr(path, '/');
	char dir[USER_PATH_MAX];
	bool pack = name && !strcmp(name + 1, "theme.7cscheme");
	if (pack) {
		size_t dlen = (size_t)(name - path);
		if (dlen >= sizeof(dir))
			return -ENAMETOOLONG;
		memcpy(dir, path, dlen);
		dir[dlen] = 0;
		if (strncmp(dir, "/data/Themes/", 13) && strncmp(dir, "/card/Themes/", 13))
			pack = false;
	}
	int rc;
	if (pack)
		rc = ui_theme_pack_remove_path(dir);
	else
		rc = unlink(path) < 0 ? -errno : 0;
	if (!rc) {
		ui_user_themes_refresh();
		ui_theme_restore();
	}
	return rc;
}

unsigned ui_user_theme_count(void) {
	ui_user_themes_load();
	return user_theme_count;
}

unsigned fw89_theme_user_count(void) {
	return ui_user_theme_count();
}

const char *ui_user_theme_id(unsigned index) {
	ui_user_themes_load();
	return index < user_theme_count ? user_themes[index].id : NULL;
}

const char *ui_user_theme_name(unsigned index) {
	ui_user_themes_load();
	return index < user_theme_count ? user_themes[index].name : NULL;
}

const char *ui_user_theme_path(unsigned index) {
	ui_user_themes_load();
	return index < user_theme_count ? user_themes[index].path : NULL;
}

int ui_user_theme_validate(const char *path) {
	struct scheme_parsed parsed;
	return path ? parse_file(path, &parsed) : -EINVAL;
}

int ui_user_theme_parse_id_data(const void *data, size_t size, char *id, size_t idlen) {
	struct scheme_parsed parsed;
	if (!data || !id || idlen < 2)
		return -EINVAL;
	int rc = parse_scheme(data, size, &parsed);
	if (rc)
		return rc;
	for (size_t i = 0; i < sizeof(parsed.id) && i + 1 < idlen; i++) {
		id[i] = parsed.id[i];
		if (!parsed.id[i])
			return 0;
	}
	return -ENAMETOOLONG;
}

int ui_user_theme_parse_id(const char *path, char *id, size_t idlen) {
	struct scheme_parsed parsed;
	if (!path || !id || idlen < 2)
		return -EINVAL;
	int rc = parse_file(path, &parsed);
	if (rc)
		return rc;
	for (size_t i = 0; i < sizeof(parsed.id) && i + 1 < idlen; i++) {
		id[i] = parsed.id[i];
		if (!parsed.id[i])
			return 0;
	}
	return -ENAMETOOLONG;
}

int ui_user_theme_find(const char *id) {
	ui_user_themes_load();
	for (unsigned i = 0; i < user_theme_count; i++)
		if (!strcmp(user_themes[i].id, id))
			return (int)i;
	return -ENOENT;
}

int ui_user_theme_parent(unsigned index) {
	ui_user_themes_load();
	return index < user_theme_count ? user_themes[index].parent : -ENOENT;
}

static bool parsed_color(const struct scheme_parsed *parsed, bool light, unsigned c,
        uint32_t *out) {
	unsigned variant = light ? 1 : 0;
	if (parsed->has_variant[variant] && parsed->mode_set[variant][c]) {
		*out = parsed->mode[variant][c];
		return true;
	}
	if (parsed->common_set[c]) {
		*out = parsed->common[c];
		return true;
	}
	return false;
}

static uint32_t resolve_user_root(const struct scheme_parsed *parsed, bool light,
        const uint32_t *parent, unsigned root) {
	uint8_t token = root_tokens[root];
	uint32_t color;
	if (token != NO_COLOR && parsed_color(parsed, light, token, &color))
		return color;
	if (parsed_color(parsed, light, root, &color))
		return color;
	return parent[root];
}

static uint32_t resolve_user_token(const struct scheme_parsed *parsed, bool light,
        const uint32_t *parent, unsigned c, unsigned depth) {
	uint32_t color;
	if (parsed_color(parsed, light, c, &color))
		return color;
	unsigned token = c - UI_C_ROOTS;
	uint8_t fallback = token_fallbacks[token];
	if (fallback == NO_COLOR || depth > 32)
		return parent[c];
	if (fallback < UI_C_ROOTS)
		return resolve_user_root(parsed, light, parent, fallback);
	return resolve_user_token(parsed, light, parent, fallback, depth + 1);
}

static int palette_of_parsed(const struct scheme_parsed *parsed, bool light,
        uint32_t out[UI_C_COUNT]) {
	const uint32_t *base = ui_theme_builtin_palette(parsed->parent, light);
	if (!base)
		return -EINVAL;
	unsigned variant = parsed->parent * 2 + (light ? 1 : 0);
	if (variant >= UI_THEME_COUNT)
		return -EINVAL;
	for (unsigned c = 0; c < UI_C_ROOTS; c++)
		out[c] = resolve_user_root(parsed, light, base, c);
	for (unsigned c = UI_C_ROOTS; c < UI_C_COUNT; c++)
		out[c] = resolve_user_token(parsed, light, base, c, 0);
	return 0;
}

static const uint16_t srgb_linear[256] = {
	0, 20, 40, 60, 80, 99, 119, 139, 159, 179, 199, 219, 241, 264, 288, 313,
	340, 367, 396, 427, 458, 491, 526, 562, 599, 637, 677, 718, 761, 805, 851, 898,
	947, 997, 1048, 1101, 1156, 1212, 1270, 1330, 1391, 1453, 1517, 1583, 1651, 1720, 1790, 1863,
	1937, 2013, 2090, 2170, 2250, 2333, 2418, 2504, 2592, 2681, 2773, 2866, 2961, 3058, 3157, 3258,
	3360, 3464, 3570, 3678, 3788, 3900, 4014, 4129, 4247, 4366, 4488, 4611, 4736, 4864, 4993, 5124,
	5257, 5392, 5530, 5669, 5810, 5953, 6099, 6246, 6395, 6547, 6700, 6856, 7014, 7174, 7335, 7500,
	7666, 7834, 8004, 8177, 8352, 8528, 8708, 8889, 9072, 9258, 9445, 9635, 9828, 10022, 10219, 10417,
	10619, 10822, 11028, 11235, 11446, 11658, 11873, 12090, 12309, 12530, 12754, 12980, 13209, 13440, 13673, 13909,
	14146, 14387, 14629, 14874, 15122, 15371, 15623, 15878, 16135, 16394, 16656, 16920, 17187, 17456, 17727, 18001,
	18277, 18556, 18837, 19121, 19407, 19696, 19987, 20281, 20577, 20876, 21177, 21481, 21787, 22096, 22407, 22721,
	23038, 23357, 23678, 24002, 24329, 24658, 24990, 25325, 25662, 26001, 26344, 26688, 27036, 27386, 27739, 28094,
	28452, 28813, 29176, 29542, 29911, 30282, 30656, 31033, 31412, 31794, 32179, 32567, 32957, 33350, 33745, 34143,
	34544, 34948, 35355, 35764, 36176, 36591, 37008, 37429, 37852, 38278, 38706, 39138, 39572, 40009, 40449, 40891,
	41337, 41785, 42236, 42690, 43147, 43606, 44069, 44534, 45002, 45473, 45947, 46423, 46903, 47385, 47871, 48359,
	48850, 49344, 49841, 50341, 50844, 51349, 51858, 52369, 52884, 53401, 53921, 54445, 54971, 55500, 56032, 56567,
	57105, 57646, 58190, 58737, 59287, 59840, 60396, 60955, 61517, 62082, 62650, 63221, 63795, 64372, 64952, 65535,
};

static uint32_t theme_luminance(uint32_t c) {
	uint32_t r = srgb_linear[(c >> 16) & 0xff];
	uint32_t g = srgb_linear[(c >> 8) & 0xff];
	uint32_t b = srgb_linear[c & 0xff];
	return (2126u * r + 7152u * g + 722u * b) / 10000u;
}

static bool theme_contrast_ok(uint32_t fg, uint32_t bg, unsigned threshold10) {
	uint32_t a = theme_luminance(fg), b = theme_luminance(bg);
	if (a < b) {
		uint32_t t = a;
		a = b;
		b = t;
	}
	/* +0.05 in the ratio, scaled to the 16-bit luminance. */
	uint32_t hi = a + 3277u, lo = b + 3277u;
	return (uint64_t)hi * 10u >= (uint64_t)lo * threshold10;
}

static const struct {
	uint8_t fg, bg, threshold10;
} theme_contrast_pairs[] = {
	{UI_C_TEXT, UI_C_BG, 45},
	{UI_C_TEXT, UI_C_SURFACE, 45},
	{UI_C_TEXT, UI_C_RAISED, 45},
	{UI_C_TEXT, UI_C_BAR, 45},
	{UI_C_TEXT2, UI_C_BG, 45},
	{UI_C_TEXT2, UI_C_SURFACE, 45},
	{UI_C_TEXT2, UI_C_RAISED, 45},
	{UI_C_TEXT2, UI_C_BAR, 45},
	{UI_C_ON_ACCENT, UI_C_ACCENT, 45},
	{UI_C_ACCENT, UI_C_BG, 30},
	{UI_C_ACCENT, UI_C_SURFACE, 30},
};

static unsigned theme_contrast_failures(const uint32_t palette[UI_C_COUNT]) {
	unsigned failures = 0;
	for (unsigned i = 0; i < sizeof(theme_contrast_pairs) / sizeof(theme_contrast_pairs[0]); i++)
		if (!theme_contrast_ok(palette[theme_contrast_pairs[i].fg],
		            palette[theme_contrast_pairs[i].bg], theme_contrast_pairs[i].threshold10))
			failures++;
	return failures;
}

static unsigned scheme_low_contrast(const struct scheme_parsed *parsed) {
	unsigned failures = 0;
	for (unsigned mode = 0; mode < 2; mode++)
		if (parsed->has_variant[mode]) {
			uint32_t palette[UI_C_COUNT];
			if (!palette_of_parsed(parsed, mode == 1, palette))
				failures += theme_contrast_failures(palette);
		}
	return failures;
}

int ui_user_theme_palette(unsigned index, bool light, uint32_t out[UI_C_COUNT]) {
	ui_user_themes_load();
	if (index >= user_theme_count)
		return -EINVAL;
	struct scheme_parsed parsed;
	int rc = parse_file(user_themes[index].path, &parsed);
	if (rc)
		return rc;
	return palette_of_parsed(&parsed, light, out);
}

static void info_from_parsed(const struct scheme_parsed *parsed, struct fw89_theme_info *info) {
	memset(info, 0, sizeof(*info));
	snprintf(info->id, sizeof(info->id), "%s", parsed->id);
	snprintf(info->name, sizeof(info->name), "%s", parsed->name);
	snprintf(info->version, sizeof(info->version), "%s", parsed->version);
	snprintf(info->author, sizeof(info->author), "%s", parsed->author);
	snprintf(info->licence, sizeof(info->licence), "%s", parsed->licence);
	snprintf(info->description, sizeof(info->description), "%s", parsed->description);
	const char *parent = fw89_theme_scheme_id(parsed->parent);
	if (parent)
		snprintf(info->parent, sizeof(info->parent), "%s", parent);
	info->modes = parsed->modes;
	info->unknown = parsed->unknown;
	info->low_contrast = scheme_low_contrast(parsed);
}

int ui_user_theme_info(unsigned index, struct fw89_theme_info *info) {
	ui_user_themes_load();
	if (index >= user_theme_count)
		return -ENOENT;
	const struct user_theme *t = &user_themes[index];
	memset(info, 0, sizeof(*info));
	snprintf(info->id, sizeof(info->id), "%s", t->id);
	snprintf(info->name, sizeof(info->name), "%s", t->name);
	snprintf(info->version, sizeof(info->version), "%s", t->version);
	snprintf(info->author, sizeof(info->author), "%s", t->author);
	snprintf(info->licence, sizeof(info->licence), "%s", t->licence);
	snprintf(info->description, sizeof(info->description), "%s", t->description);
	const char *parent = fw89_theme_scheme_id(t->parent);
	if (parent)
		snprintf(info->parent, sizeof(info->parent), "%s", parent);
	info->modes = t->modes;
	info->unknown = t->unknown;
	info->low_contrast = t->low_contrast;
	return 0;
}

int ui_user_theme_file_info(const char *path, struct fw89_theme_info *info) {
	struct scheme_parsed parsed;
	int rc = parse_file(path, &parsed);
	if (!rc)
		info_from_parsed(&parsed, info);
	return rc;
}

int ui_user_theme_data_info(const char *data, size_t size, struct fw89_theme_info *info) {
	struct scheme_parsed parsed;
	int rc = parse_scheme(data, size, &parsed);
	if (!rc)
		info_from_parsed(&parsed, info);
	return rc;
}

int ui_user_theme_data_palette(const char *data, size_t size, bool light,
        uint32_t out[UI_C_COUNT], unsigned *parent, unsigned *modes) {
	struct scheme_parsed parsed;
	int rc = parse_scheme(data, size, &parsed);
	if (rc)
		return rc;
	if (parent)
		*parent = parsed.parent;
	if (modes)
		*modes = parsed.modes;
	return palette_of_parsed(&parsed, light, out);
}

static int write_file_atomic(const char *path, const char *data, size_t size) {
	char tmp[USER_PATH_MAX + 8];
	int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	if (n < 0 || (size_t)n >= sizeof(tmp))
		return -ENAMETOOLONG;
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	if (fd < 0)
		return -errno;
	int rc = 0;
	size_t done = 0;
	while (done < size) {
		ssize_t wrote = write(fd, data + done, size - done);
		if (wrote < 0) {
			if (errno == EINTR)
				continue;
			rc = -errno;
			break;
		}
		if (!wrote) {
			rc = -EIO;
			break;
		}
		done += (size_t)wrote;
	}
	if (close(fd) && !rc)
		rc = -errno;
	if (!rc && access(path, F_OK) == 0) {
		char bak[USER_PATH_MAX + 8];
		n = snprintf(bak, sizeof(bak), "%s.bak", path);
		if (n < 0 || (size_t)n >= sizeof(bak)) {
			rc = -ENAMETOOLONG;
		} else {
			unlink(bak);
			if (rename(path, bak) < 0) {
				rc = -errno;
			} else if (rename(tmp, path) < 0) {
				rc = -errno;
				rename(bak, path);
			} else {
				unlink(bak);
			}
		}
	} else if (!rc) {
		if (rename(tmp, path) < 0)
			rc = -errno;
	}
	if (rc)
		unlink(tmp);
	return rc;
}

int ui_user_theme_store(const char *id, const char *data, size_t size) {
	if (!id || !*id || !data)
		return -EINVAL;
	ui_user_themes_load();
	char path[USER_PATH_MAX];
	int index = -1;
	for (unsigned i = 0; i < user_theme_count; i++)
		if (!strcmp(user_themes[i].id, id)) {
			index = (int)i;
			break;
		}
	if (index >= 0) {
		snprintf(path, sizeof(path), "%s", user_themes[index].path);
	} else {
		if (user_theme_count >= USER_THEMES_MAX)
			return -ENOSPC;
		int n = snprintf(path, sizeof(path), "/data/Shared/Downloads/%s.7cscheme", id);
		if (n < 0 || (size_t)n >= sizeof(path))
			return -ENAMETOOLONG;
		mkdir("/data/Shared", 0755);
		mkdir("/data/Shared/Downloads", 0755);
	}
	int rc = write_file_atomic(path, data, size);
	if (!rc)
		ui_user_themes_refresh();
	return rc;
}

int ui_user_theme_export(unsigned index, const char *folder, char *path, size_t len) {
	ui_user_themes_load();
	if (index >= user_theme_count || !folder || !*folder)
		return -EINVAL;
	char dest[512];
	for (unsigned n = 0; n < 100; n++) {
		int w;
		if (n)
			w = snprintf(dest, sizeof(dest), "%s/%s-%u.7cscheme", folder,
			        user_themes[index].id, n);
		else
			w = snprintf(dest, sizeof(dest), "%s/%s.7cscheme", folder, user_themes[index].id);
		if (w < 0 || (size_t)w >= sizeof(dest))
			return -ENAMETOOLONG;
		if (len && strlen(dest) + 1 > len)
			return -ENAMETOOLONG;
		int out = open(dest, O_WRONLY | O_CREAT | O_EXCL, 0600);
		if (out < 0) {
			if (errno == EEXIST)
				continue;
			return -errno;
		}
		int in = open(user_themes[index].path, O_RDONLY);
		int rc = in < 0 ? -errno : 0;
		char buf[1024];
		while (!rc) {
			ssize_t got = read(in, buf, sizeof(buf));
			if (got < 0) {
				if (errno == EINTR)
					continue;
				rc = -errno;
				break;
			}
			if (!got)
				break;
			size_t done = 0;
			while (done < (size_t)got) {
				ssize_t wrote = write(out, buf + done, (size_t)got - done);
				if (wrote < 0) {
					if (errno == EINTR)
						continue;
					rc = -errno;
					break;
				}
				if (!wrote) {
					rc = -EIO;
					break;
				}
				done += (size_t)wrote;
			}
		}
		if (in >= 0)
			close(in);
		if (close(out) && !rc)
			rc = -errno;
		if (rc) {
			unlink(dest);
			return rc;
		}
		if (path)
			snprintf(path, len, "%s", dest);
		return 0;
	}
	return -EEXIST;
}
