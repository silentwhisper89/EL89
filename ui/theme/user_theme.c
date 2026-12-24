/* SPDX-License-Identifier: MIT */
/*
 * User colour schemes: the old 7cmOS .7cscheme files. A file is found on the memory card or
 * in the shared download folder, inherits a built-in scheme and overrides semantic tokens.
 * The current UI has 19 root colours; the old token-to-root table (theme_aliases.h) turns
 * the semantic overrides into those roots. Anything the current UI does not use is ignored.
 */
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

#include "ui/core.h"
#include "theme_aliases.h"

#define SCHEME_MAX (64u * 1024u)
#define USER_THEMES_MAX 32
#define USER_PATH_MAX 160

struct scheme_parsed {
	char id[48], name[100], version[32], inherits[64];
	bool schema, has_variant[2];
	uint32_t common[UI_C_COUNT], mode[2][UI_C_COUNT];
	uint8_t common_set[UI_C_COUNT], mode_set[2][UI_C_COUNT];
	unsigned parent;
};

struct user_theme {
	char id[48], name[100], path[USER_PATH_MAX];
	uint8_t parent;
};

static struct user_theme user_themes[USER_THEMES_MAX];
static unsigned user_theme_count;
static bool user_themes_loaded;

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

static int alias_lookup(const char *name) {
	int lo = 0, hi = (int)(sizeof(ui_theme_aliases) / sizeof(ui_theme_aliases[0])) - 1;
	while (lo <= hi) {
		int mid = (lo + hi) / 2;
		int c = strcmp(name, ui_theme_aliases[mid].name);
		if (!c)
			return ui_theme_aliases[mid].color;
		if (c < 0)
			hi = mid - 1;
		else
			lo = mid + 1;
	}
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

static bool parse_colors(struct jp *j, uint32_t *colors, uint8_t *set, int depth) {
	if (depth > 32 || !jp_expect(j, '{'))
		return false;
	if (jp_expect(j, '}'))
		return true;
	for (;;) {
		char key[128];
		size_t klen;
		if (!jp_string(j, key, sizeof(key), &klen) || !jp_expect(j, ':'))
			return false;
		int root = klen < sizeof(key) ? alias_lookup(key) : -1;
		if (root < 0 || root >= UI_C_COUNT) {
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
			if (!parse_colors(j, out->mode[mode], out->mode_set[mode], 1))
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
			if (!jp_uint(&j, &v) || v != 1)
				return -EINVAL;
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
		} else if (known && !strcmp(key, "inherits")) {
			size_t vlen;
			if (!jp_string(&j, out->inherits, sizeof(out->inherits), &vlen) ||
			        vlen >= sizeof(out->inherits))
				return -EINVAL;
		} else if (known && !strcmp(key, "common")) {
			if (!parse_colors(&j, out->common, out->common_set, 1))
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
			result = -E2BIG;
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
	snprintf(t->path, sizeof(t->path), "%s", path);
	t->parent = (uint8_t)parsed.parent;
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
	scan_dir("/card");
	scan_dir("/data/Shared/Downloads");
	scan_packs("/data/Themes");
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
				rc = -E2BIG;
				break;
			}
		}
		close(fd);
		if (!rc) {
			mkdir("/data/Shared", 0755);
			mkdir("/data/Shared/Downloads", 0755);
			const char *tmp = "/data/Shared/Downloads/.theme-import.tmp";
			int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
			if (out < 0)
				rc = -errno;
			else {
				size_t done = 0;
				while (!rc && done < total) {
					ssize_t wrote = write(out, buf + done, total - done);
					if (wrote < 0) {
						if (errno == EINTR)
							continue;
						rc = -errno;
					} else {
						done += (size_t)wrote;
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

int ui_user_theme_palette(unsigned index, bool light, uint32_t out[UI_C_COUNT]) {
	ui_user_themes_load();
	if (index >= user_theme_count)
		return -EINVAL;
	struct scheme_parsed parsed;
	int rc = parse_file(user_themes[index].path, &parsed);
	if (rc)
		return rc;
	const uint32_t *base = ui_theme_builtin_palette(parsed.parent, light);
	if (!base)
		return -EINVAL;
	for (unsigned i = 0; i < UI_C_COUNT; i++)
		out[i] = parsed.common_set[i] ? parsed.common[i] : base[i];
	for (unsigned i = 0; i < UI_C_COUNT; i++)
		if (parsed.has_variant[light ? 1 : 0] &&
		        parsed.mode_set[light ? 1 : 0][i])
			out[i] = parsed.mode[light ? 1 : 0][i];
	return 0;
}
