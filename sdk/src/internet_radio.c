/* SPDX-License-Identifier: MIT */
/* Fasoley Radio's station catalogue, stored as a small text file in FW89's settings. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include <platform/paths.h>

#include <fw89/internet_radio.h>

#define STORE_FILE FW89_VAR_SETTINGS "/radio.stations"
#define STORE_TMP  STORE_FILE ".tmp"
#define MAX_STATIONS 64

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

struct row {
	struct fw89_radio_station station;
};

static int valid_text(const char *s, size_t n) {
	return s && memchr(s, 0, n) && !strpbrk(s, "\r\n\t");
}

static int valid_station(const struct fw89_radio_station *s) {
	if (!s || !valid_text(s->name, sizeof(s->name)) || !*s->name ||
	    !valid_text(s->url, sizeof(s->url)) || !*s->url)
		return 0;
	if (strncmp(s->url, "http://", 7) && strncmp(s->url, "https://", 8))
		return 0;
	const char *host = !strncmp(s->url, "http://", 7) ? s->url + 7 : s->url + 8;
	return *host && !strchr("/?#", *host) && !strpbrk(s->url, " \t\r\n");
}

/* The stations built into FasoleyRadio_ELKA.elf (EL71; the ELKA target excludes the
   SGOLD/NSG-only extra selections). Fasoley Radio is the default, as in the ELF. */
static const struct {
	const char *name, *url;
} builtin[] = {
	{"Fasoley Radio", "https://fasoley.net/radio_128.mp3"},
	{"Relax on Radio 96k", "http://streaming.radiodancefloor.it:443/"},
	{"MANGORADIO 128k", "https://mangoradio.stream.laut.fm/mangoradio"},
	{"Dance Wave! 128k", "https://dancewave.online/dance.mp3"},
	{"Classic Vinyl HD 320k", "https://icecast.walmradio.com:8443/classic"},
	{"RFE/RL Radio Farda", "http://rfe21.akacast.akamaistream.net/7/751/437779/v1/ibb.akacast.akamaistream.net/rfe21"},
	{"RFI Afrique 64k", "http://live02.rfi.fr/rfiafrique-64.mp3"},
	{"Mosaique FM 90k", "http://radio.mosaiquefm.net:8000/mosalive"},
	{"parsa 64k", "http://parsa.icdndhcp.com:18000/stream"},
	{"Faz 128k", "http://www.radiofaaz.com:8000/radiofaaz"},
	{"Your Classical - Relax 128k", "http://relax.stream.publicradio.org/relax.mp3"},
	{".977 Country 128k", "http://15113.live.streamtheworld.com:3690/977_COUNTRY_SC"},
	{"RFI-Afrique 96k", "http://live02.rfi.fr/rfiafrique-96k.mp3"},
	{"Радио Русские Песни 128k", "http://listen.rusongs.ru/ru-mp3-128"},
	{".977 80s 128k", "http://29318.live.streamtheworld.com/977_80_SC"},
	{".977 Hitz 128k", "http://14123.live.streamtheworld.com/977_HITS_SC"},
	{"Dance Wave Retro! 128k", "https://dancewave.online/retrodance.mp3"},
	{"Frisky 96k", "http://stream2.friskyradio.com/frisky_mp3_hi"},
	{"Шансон Радио", "http://chanson.hostingradio.ru:8041/chanson128.mp3"},
	{"Дорожное радио", "http://dorognoe.hostingradio.ru:8000/dorognoe"},
	{"LBC Radio 48k", "http://media-sov.musicradio.com/LBC973MP3Low"},
	{"Европа плюс", "http://ep128server.streamr.ru:8030/ep128"},
	{"Radio Sarcheshme 96k", "http://sarcheshmeh.icdndhcp.com:18452/stream"},
	{"Radio Caroline 128k", "http://78.129.202.200:8040/;"},
	{"SomaFM Groove Salad 128k", "https://ice5.somafm.com/groovesalad-128-mp3"},
};

static void seed(struct fw89_radio_station *rows, unsigned *count) {
	unsigned n = sizeof(builtin) / sizeof(builtin[0]);
	if (n > MAX_STATIONS)
		n = MAX_STATIONS;
	if (rows) {
		for (unsigned i = 0; i < n; i++) {
			memset(&rows[i], 0, sizeof(rows[i]));
			rows[i].id = (int64_t)i + 1;
			snprintf(rows[i].name, sizeof(rows[i].name), "%s", builtin[i].name);
			snprintf(rows[i].url, sizeof(rows[i].url), "%s", builtin[i].url);
		}
	}
	*count = n;
}

/* Caller holds lock. Returns the number of rows; rows == NULL only counts. */
static unsigned load(struct fw89_radio_station *rows, unsigned capacity) {
	FILE *f = fopen(STORE_FILE, "r");
	char line[512];
	unsigned n = 0;
	if (f) {
		while (fgets(line, sizeof(line), f)) {
			if (line[0] == '#')
				continue;
			char *id = line;
			char *name = strchr(id, '\t');
			if (!name)
				continue;
			*name++ = 0;
			char *url = strchr(name, '\t');
			if (!url)
				continue;
			*url++ = 0;
			char *nl = strchr(url, '\n');
			if (nl)
				*nl = 0;
			nl = strchr(name, '\r');
			if (nl)
				*nl = 0;
			char *end;
			long long v = strtoll(id, &end, 10);
			if (!*id || *end || v <= 0 || !*name)
				continue;
			if (rows && n < capacity) {
				memset(&rows[n], 0, sizeof(rows[n]));
				rows[n].id = v;
				snprintf(rows[n].name, sizeof(rows[n].name), "%s", name);
				snprintf(rows[n].url, sizeof(rows[n].url), "%s", url);
			}
			n++;
		}
		fclose(f);
	}
	if (!n)
		seed(rows, &n);
	return n;
}

static int store(const struct fw89_radio_station *rows, unsigned count) {
	mkdir(FW89_VAR_SETTINGS, 0700);
	FILE *f = fopen(STORE_TMP, "w");
	if (!f)
		return -EIO;
	fprintf(f, "#radio1\n");
	for (unsigned i = 0; i < count; i++) {
		const struct fw89_radio_station *s = &rows[i];
		if (!valid_station(s))
			continue;
		fprintf(f, "%lld\t%s\t%s\n", (long long)s->id, s->name, s->url);
	}
	if (fflush(f)) {
		fclose(f);
		remove(STORE_TMP);
		return -EIO;
	}
	fclose(f);
	if (rename(STORE_TMP, STORE_FILE)) {
		if (unlink(STORE_FILE) && errno != ENOENT) {
			remove(STORE_TMP);
			return -EIO;
		}
		if (rename(STORE_TMP, STORE_FILE)) {
			FILE *direct = fopen(STORE_FILE, "w");
			if (!direct) {
				remove(STORE_TMP);
				return -EIO;
			}
			fprintf(direct, "#radio1\n");
			for (unsigned i = 0; i < count; i++) {
				const struct fw89_radio_station *s = &rows[i];
				if (valid_station(s))
					fprintf(direct, "%lld\t%s\t%s\n", (long long)s->id, s->name, s->url);
			}
			if (fflush(direct) || ferror(direct)) {
				fclose(direct);
				remove(STORE_TMP);
				return -EIO;
			}
			fclose(direct);
			remove(STORE_TMP);
		}
	}
	return 0;
}

int fw89_radio_list(struct fw89_radio_station **rows, size_t *count) {
	if (!rows || !count)
		return -EINVAL;
	pthread_mutex_lock(&lock);
	struct stat st;
	bool missing = stat(STORE_FILE, &st) != 0;
	unsigned n = load(NULL, 0);
	struct fw89_radio_station *out = calloc(MAX_STATIONS, sizeof(*out));
	if (!out) {
		pthread_mutex_unlock(&lock);
		return -ENOMEM;
	}
	load(out, n);
	if (n == 1 && !strcmp(out[0].name, "Fasoley.FM") &&
	    !strcmp(out[0].url, "http://fasoley.net/radio.mp3")) {
		/* Upgrade the first radio build's single default to the full ELF list. */
		missing = true;
		seed(out, &n);
	}
	if (missing)
		store(out, n);
	*rows = out;
	*count = n;
	pthread_mutex_unlock(&lock);
	return 0;
}

int fw89_radio_save(const struct fw89_radio_station *s) {
	if (!valid_station(s))
		return -EINVAL;
	pthread_mutex_lock(&lock);
	unsigned n = load(NULL, 0);
	struct fw89_radio_station *rows = calloc(n + 1, sizeof(*rows));
	if (!rows) {
		pthread_mutex_unlock(&lock);
		return -ENOMEM;
	}
	load(rows, n);
	unsigned at = n;
	if (s->id) {
		for (unsigned i = 0; i < n; i++)
			if (rows[i].id == s->id) {
				at = i;
				break;
			}
		if (at == n) {
			free(rows);
			pthread_mutex_unlock(&lock);
			return -ENOENT;
		}
	}
	for (unsigned i = 0; i < n; i++)
		if (i != at && !strcmp(rows[i].url, s->url)) {
			free(rows);
			pthread_mutex_unlock(&lock);
			return -EEXIST;
		}
	if (n >= MAX_STATIONS && at == n) {
		free(rows);
		pthread_mutex_unlock(&lock);
		return -ENOSPC;
	}
	long long next = 1;
	for (unsigned i = 0; i < n; i++)
		if (rows[i].id >= next)
			next = rows[i].id + 1;
	if (at == n)
		n++;
	rows[at] = *s;
	if (!rows[at].id)
		rows[at].id = next;
	int rc = store(rows, n);
	free(rows);
	pthread_mutex_unlock(&lock);
	return rc;
}

int fw89_radio_remove(int64_t id) {
	if (id <= 0)
		return -EINVAL;
	pthread_mutex_lock(&lock);
	unsigned n = load(NULL, 0);
	struct fw89_radio_station *rows = calloc(n, sizeof(*rows));
	if (!rows) {
		pthread_mutex_unlock(&lock);
		return -ENOMEM;
	}
	load(rows, n);
	unsigned at = n;
	for (unsigned i = 0; i < n; i++)
		if (rows[i].id == id) {
			at = i;
			break;
		}
	if (at == n) {
		free(rows);
		pthread_mutex_unlock(&lock);
		return -ENOENT;
	}
	memmove(rows + at, rows + at + 1, (n - at - 1) * sizeof(*rows));
	int rc = store(rows, n - 1);
	free(rows);
	pthread_mutex_unlock(&lock);
	return rc;
}
