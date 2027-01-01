/* SPDX-License-Identifier: MIT */
/*
 * Internet radio playback for the 7cmOS Music screen, ported from the 7cmOS Linux
 * stream queue to FW89's audiod feeds and its Mbed TLS client.
 */
#pragma GCC diagnostic ignored "-Wformat-truncation"
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <audiod/audiod.h>
#include <audiod/feed.h>
#include <fw89/stream.h>
#include <fw89/tls.h>
#include <tags/tags.h>

extern int sdk_audio_call(uint16_t type, const struct audiod_msg *m, size_t len,
        struct audiod_status *st);

#define URL_MAX 512
#define HEADER_MAX 8192
#define FEED_CAP (288 * 1024)
#define CONN_BUF 2048
#define STREAM_STACK (64 * 1024) /* TLS, HTTP and play()'s reader and read buffer */
#define IO_TIMEOUT_MS 30000
#define CONNECT_TIMEOUT_MS 15000
#define SILENT_MS 15000

struct stream_url {
	bool https;
	char host[128];
	char port[8];
	char path[URL_MAX];
};

struct conn {
	int fd;
	fw89_tls *tls;
	uint8_t buf[CONN_BUF];
	size_t pos, len;
	unsigned ticket;
	unsigned long long last_rx;
};

struct icy {
	unsigned interval, audio_left, meta_left, meta_used;
	char metadata[4081];
	char title[256];
	bool changed;
};

struct reader {
	struct conn conn;
	struct icy icy;
	unsigned ticket;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static struct fw89_stream_state state;
static char source[URL_MAX];
static unsigned generation;
static struct fw89_session_item *queue;
static bool started;
static struct audiod_feed *active_feed;

static unsigned long long monotonic_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned long long)ts.tv_sec * 1000ull + (unsigned long long)ts.tv_nsec / 1000000ull;
}

static bool current(unsigned ticket) {
	pthread_mutex_lock(&lock);
	bool ok = ticket == generation;
	pthread_mutex_unlock(&lock);
	return ok;
}

static void phase(unsigned ticket, enum fw89_stream_phase p, int error) {
	pthread_mutex_lock(&lock);
	if (generation == ticket) {
		state.phase = p;
		state.error = error;
	}
	pthread_mutex_unlock(&lock);
}

static void update_tags(unsigned ticket, const char *tag) {
	char artist[128] = "", title[128] = "";
	const char *sep = strstr(tag, " - ");
	if (sep) {
		snprintf(artist, sizeof(artist), "%.*s", (int)(sep - tag), tag);
		snprintf(title, sizeof(title), "%s", sep + 3);
	} else {
		snprintf(title, sizeof(title), "%s", tag);
	}
	pthread_mutex_lock(&lock);
	if (generation == ticket && queue) {
		snprintf(state.artist, sizeof(state.artist), "%s", artist);
		snprintf(state.title, sizeof(state.title), "%s", title);
	}
	pthread_mutex_unlock(&lock);
}

static bool owner_ok(const char *owner) {
	return owner && *owner && strlen(owner) < sizeof(state.owner) &&
	       strspn(owner, "abcdefghijklmnopqrstuvwxyz0123456789-") == strlen(owner);
}

static bool iequal(const char *a, size_t n, const char *b) {
	return strlen(b) == n && !strncasecmp(a, b, n);
}

static int parse_url(const char *text, struct stream_url *u) {
	char buf[URL_MAX];
	size_t n = strlen(text);
	while (*text == ' ' || *text == '\t')
		text++;
	while (n && (text[n - 1] == ' ' || text[n - 1] == '\t' || text[n - 1] == '\r' ||
	             text[n - 1] == '\n'))
		n--;
	if (!n || n >= sizeof(buf))
		return -ENAMETOOLONG;
	memcpy(buf, text, n);
	buf[n] = 0;
	char *p = buf;
	char *scheme = strstr(p, "://");
	if (scheme) {
		size_t sn = (size_t)(scheme - p);
		if (!iequal(p, sn, "http") && !iequal(p, sn, "https"))
			return -EINVAL;
		u->https = iequal(p, sn, "https");
		p = scheme + 3;
	} else {
		u->https = false;
	}
	char *authority = p;
	while (*p && *p != '/' && *p != '?' && *p != '#')
		p++;
	size_t an = (size_t)(p - authority);
	if (!an)
		return -EINVAL;
	char *colon = memchr(authority, ':', an);
	u->port[0] = 0;
	if (colon) {
		size_t pn = an - (size_t)(colon - authority) - 1;
		if (pn == 0 || pn > 5)
			return -EINVAL;
		for (size_t i = 0; i < pn; i++)
			if (colon[1 + i] < '0' || colon[1 + i] > '9')
				return -EINVAL;
		memcpy(u->port, colon + 1, pn);
		u->port[pn] = 0;
		an = (size_t)(colon - authority);
	}
	if (!an || an >= sizeof(u->host))
		return -EINVAL;
	for (size_t i = 0; i < an; i++)
		u->host[i] = (char)tolower((unsigned char)authority[i]);
	u->host[an] = 0;
	const char *path = *p ? p : "/";
	char *hash = strchr(path, '#');
	n = hash ? (size_t)(hash - path) : strlen(path);
	if (n >= sizeof(u->path))
		return -ENAMETOOLONG;
	memcpy(u->path, path, n);
	u->path[n] = 0;
	return 0;
}

static int url_port(const struct stream_url *u) {
	return *u->port ? atoi(u->port) : u->https ? 443 : 80;
}

static bool url_ok(const char *url) {
	if (!url || strlen(url) >= URL_MAX || strpbrk(url, " \t\r\n"))
		return false;
	return !parse_url(url, &(struct stream_url){0});
}

static int resolve(const struct stream_url *u, struct sockaddr_in *sa) {
	struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM}, *ai;
	memset(sa, 0, sizeof(*sa));
	sa->sin_family = AF_INET;
	sa->sin_port = htons((uint16_t)url_port(u));
	if (inet_pton(AF_INET, u->host, &sa->sin_addr) == 1)
		return 0;
	int r = getaddrinfo(u->host, NULL, &hints, &ai);
	if (r)
		return -ENOENT;
	*sa = *(struct sockaddr_in *)ai->ai_addr;
	sa->sin_port = htons((uint16_t)url_port(u));
	freeaddrinfo(ai);
	return 0;
}

static void set_timeout(int fd, int name, unsigned ms) {
	struct timeval tv = {.tv_sec = (time_t)(ms / 1000),
	                     .tv_usec = (suseconds_t)((ms % 1000) * 1000)};
	setsockopt(fd, SOL_SOCKET, name, &tv, sizeof(tv));
}

static int connect_within(int fd, const struct sockaddr *sa, socklen_t len, unsigned ms) {
	int flags = fcntl(fd, F_GETFL, 0);
	if (flags < 0)
		return -errno;
	fcntl(fd, F_SETFL, flags | O_NONBLOCK);
	int rc = connect(fd, sa, len);
	if (rc && errno != EINPROGRESS) {
		rc = -errno;
	} else if (rc) {
		struct pollfd pfd = {.fd = fd, .events = POLLOUT};
		rc = poll(&pfd, 1, (int)ms);
		if (rc <= 0) {
			rc = -ETIMEDOUT;
		} else {
			int err = 0;
			socklen_t n = sizeof(err);
			if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &n) < 0)
				rc = -errno;
			else
				rc = err ? -err : 0;
		}
	}
	fcntl(fd, F_SETFL, flags);
	return rc;
}

static void conn_close(struct conn *c) {
	if (c->tls) {
		fw89_tls_close(c->tls);
		c->tls = NULL;
	}
	if (c->fd >= 0) {
		close(c->fd);
		c->fd = -1;
	}
	c->pos = c->len = 0;
}

static int conn_open(struct conn *c, const struct stream_url *u, unsigned ticket) {
	struct sockaddr_in sa;
	printf("stream: resolve %s\n", u->host);
	int rc = resolve(u, &sa);
	printf("stream: resolve %s rc=%d\n", u->host, rc);
	if (rc)
		return rc;
	c->fd = socket(AF_INET, SOCK_STREAM, 0);
	if (c->fd < 0)
		return -errno;
	set_timeout(c->fd, SO_SNDTIMEO, IO_TIMEOUT_MS);
	set_timeout(c->fd, SO_RCVTIMEO, 1000);
	printf("stream: connect %s:%u\n", u->host, url_port(u));
	rc = connect_within(c->fd, (struct sockaddr *)&sa, sizeof(sa), CONNECT_TIMEOUT_MS);
	printf("stream: connect %s rc=%d\n", u->host, rc);
	if (rc) {
		conn_close(c);
		return rc;
	}
	c->ticket = ticket;
	c->last_rx = monotonic_ms();
	if (!u->https)
		return 0;
	c->tls = fw89_tls_new(u->host);
	if (!c->tls) {
		conn_close(c);
		return -ENOMEM;
	}
	unsigned long long tls_start = monotonic_ms();
	for (;;) {
		if (!current(ticket)) {
			conn_close(c);
			return -EPIPE;
		}
		rc = fw89_tls_open(c->tls, c->fd);
		if (!rc) {
			printf("stream: tls open %s\n", u->host);
			return 0;
		}
		if (rc != -EAGAIN) {
			printf("stream: tls open %s rc=%d\n", u->host, rc);
			conn_close(c);
			return rc;
		}
		if (monotonic_ms() - tls_start > CONNECT_TIMEOUT_MS) {
			printf("stream: tls open %s timeout\n", u->host);
			conn_close(c);
			return -ETIMEDOUT;
		}
	}
}

static int conn_fill(struct conn *c) {
	if (c->pos < c->len)
		return 1;
	for (;;) {
		if (!current(c->ticket))
			return -EPIPE;
		int n;
		if (c->tls)
			n = fw89_tls_read(c->tls, c->buf, sizeof(c->buf));
		else
			n = (int)recv(c->fd, c->buf, sizeof(c->buf), 0);
		if (n > 0) {
			c->last_rx = monotonic_ms();
			c->pos = 0;
			c->len = (size_t)n;
			return 1;
		}
		if (n == 0)
			return 0;
		if (c->tls) {
			if (n == -EAGAIN) {
				if (monotonic_ms() - c->last_rx > SILENT_MS)
					return -ETIMEDOUT;
				continue;
			}
			return n;
		}
		if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
			if (monotonic_ms() - c->last_rx > SILENT_MS)
				return -ETIMEDOUT;
			continue;
		}
		return -errno;
	}
}

static int conn_getc(struct conn *c) {
	int rc = conn_fill(c);
	if (rc <= 0)
		return rc;
	return c->buf[c->pos++];
}

static int conn_read(struct conn *c, void *out, size_t cap) {
	if (!cap)
		return 0;
	if (c->pos < c->len) {
		size_t n = c->len - c->pos;
		if (n > cap)
			n = cap;
		memcpy(out, c->buf + c->pos, n);
		c->pos += n;
		return (int)n;
	}
	for (;;) {
		if (!current(c->ticket))
			return -EPIPE;
		int n;
		if (c->tls)
			n = fw89_tls_read(c->tls, out, cap);
		else
			n = (int)recv(c->fd, out, cap, 0);
		if (n > 0) {
			c->last_rx = monotonic_ms();
			return n;
		}
		if (n == 0)
			return 0;
		if (c->tls) {
			if (n == -EAGAIN) {
				if (monotonic_ms() - c->last_rx > SILENT_MS)
					return -ETIMEDOUT;
				continue;
			}
			return n;
		}
		if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
			if (monotonic_ms() - c->last_rx > SILENT_MS)
				return -ETIMEDOUT;
			continue;
		}
		return -errno;
	}
}

static int conn_write(struct conn *c, const void *data, size_t len) {
	const uint8_t *p = data;
	unsigned long long started = monotonic_ms();
	while (len) {
		if (!current(c->ticket))
			return -EPIPE;
		int n;
		if (c->tls)
			n = fw89_tls_write(c->tls, p, len);
		else
			n = (int)send(c->fd, p, len, 0);
		if (n > 0) {
			p += n;
			len -= (size_t)n;
			continue;
		}
		if (n == 0)
			return -ECONNRESET;
		if (monotonic_ms() - started > IO_TIMEOUT_MS)
			return -ETIMEDOUT;
		if (c->tls) {
			if (n == -EAGAIN)
				continue;
			return n;
		}
		if (errno == EINTR)
			continue;
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			continue;
		return -errno;
	}
	return 0;
}

static int make_absolute(const char *base, const char *loc, char *out, size_t cap) {
	if (!strncasecmp(loc, "http://", 7) || !strncasecmp(loc, "https://", 8)) {
		if (strlen(loc) >= cap)
			return -ENAMETOOLONG;
		strcpy(out, loc);
		return 0;
	}
	struct stream_url b;
	int rc = parse_url(base, &b);
	if (rc)
		return rc;
	if (!strncmp(loc, "//", 2)) {
		snprintf(out, cap, "%s:%s", b.https ? "https" : "http", loc);
		return 0;
	}
	if (*loc == '/') {
		snprintf(out, cap, "%s://%s%s%s%s", b.https ? "https" : "http", b.host,
		         b.port[0] ? ":" : "", b.port, loc);
		return 0;
	}
	char dir[URL_MAX];
	snprintf(dir, sizeof(dir), "%s", b.path);
	char *slash = strrchr(dir, '/');
	if (slash)
		slash[1] = 0;
	else
		strcpy(dir, "/");
	snprintf(out, cap, "%s://%s%s%s%s%s", b.https ? "https" : "http", b.host,
	         b.port[0] ? ":" : "", b.port, dir, loc);
	return 0;
}

static int header_value(const char *headers, const char *name, char *out, size_t cap) {
	size_t namelen = strlen(name);
	const char *p = headers;
	while ((p = strstr(p, "\r\n"))) {
		p += 2;
		if (!strncasecmp(p, name, namelen)) {
			const char *v = p + namelen;
			while (*v == ' ' || *v == '\t')
				v++;
			const char *end = strstr(v, "\r\n");
			size_t n = end ? (size_t)(end - v) : strlen(v);
			if (n >= cap)
				n = cap - 1;
			memcpy(out, v, n);
			out[n] = 0;
			return 1;
		}
	}
	return 0;
}

static int reader_open(struct reader *r, const char *url, unsigned ticket) {
	char request[1024], headers[HEADER_MAX], redirect[URL_MAX];
	char current[URL_MAX];
	memset(r, 0, sizeof(*r));
	r->conn.fd = -1;
	snprintf(current, sizeof(current), "%s", url);
	for (unsigned redirects = 0; redirects < 6; redirects++) {
		struct stream_url u;
		int rc = parse_url(current, &u);
		if (rc)
			return rc;
		rc = conn_open(&r->conn, &u, ticket);
		if (rc)
			return rc;
		snprintf(request, sizeof(request),
		         "GET %s HTTP/1.0\r\nHost: %s%s%s\r\nUser-Agent: FW89-Radio/1.0\r\n"
		         "Accept: */*\r\nIcy-MetaData: 1\r\nConnection: close\r\n\r\n",
		         u.path, u.host, u.port[0] ? ":" : "", u.port);
		printf("stream: GET %s\n", u.path);
		rc = conn_write(&r->conn, request, strlen(request));
		printf("stream: GET sent rc=%d\n", rc);
		if (rc)
			return rc;
		size_t n = 0;
		for (;;) {
			if (n + 1 >= sizeof(headers)) {
				rc = -EOVERFLOW;
				goto fail;
			}
			int c = conn_getc(&r->conn);
			if (c < 0) {
				rc = c;
				goto fail;
			}
			if (c == 0) {
				rc = -ECONNRESET;
				goto fail;
			}
			headers[n++] = (char)c;
			if ((n >= 4 && !memcmp(headers + n - 4, "\r\n\r\n", 4)) ||
			    (n >= 2 && headers[n - 2] == '\n' && headers[n - 1] == '\n'))
				break;
		}
		headers[n] = 0;
		printf("stream: headers %u bytes\n", (unsigned)n);
		char *eol = strstr(headers, "\r\n");
		if (!eol)
			eol = strchr(headers, '\n');
		int code = 0;
		if (eol) {
			char *sp = memchr(headers, ' ', (size_t)(eol - headers));
			if (sp)
				code = atoi(sp + 1);
		}
		if (code >= 300 && code < 400 &&
		    header_value(headers, "location:", redirect, sizeof(redirect))) {
			rc = make_absolute(current, redirect, current, sizeof(current));
			if (rc)
				goto fail;
			conn_close(&r->conn);
			continue;
		}
		if (code < 200 || code >= 300) {
			rc = -EPROTO;
			goto fail;
		}
		char meta[32];
		r->icy.interval = 0;
		if (header_value(headers, "icy-metaint:", meta, sizeof(meta))) {
			long v = strtol(meta, NULL, 10);
			if (v > 0 && v <= (long)(16 * 1024 * 1024)) {
				r->icy.interval = (unsigned)v;
				r->icy.audio_left = (unsigned)v;
			}
		}
		r->ticket = ticket;
		return 0;
fail:
		conn_close(&r->conn);
		return rc;
	}
	return -ELOOP;
}

static size_t icy_audio(struct icy *y, uint8_t *buf, size_t n) {
	if (!y->interval)
		return n;
	size_t pos = 0, out = 0;
	y->changed = false;
	while (pos < n) {
		if (y->meta_left) {
			size_t take = n - pos;
			if (take > y->meta_left)
				take = y->meta_left;
			if (y->meta_used + take > sizeof(y->metadata) - 1)
				take = sizeof(y->metadata) - 1 - y->meta_used;
			if (take) {
				memcpy(y->metadata + y->meta_used, buf + pos, take);
				y->meta_used += (unsigned)take;
				pos += take;
				y->meta_left -= (unsigned)take;
			}
			if (y->meta_left) {
				/* The metadata is longer than our buffer: discard the rest. */
				size_t drop = n - pos;
				if (drop > y->meta_left)
					drop = y->meta_left;
				pos += drop;
				y->meta_left -= (unsigned)drop;
			}
			if (!y->meta_left) {
				y->metadata[y->meta_used] = 0;
				char *value = strstr(y->metadata, "StreamTitle='");
				if (value) {
					value += 13;
					char *end = strstr(value, "';");
					if (end)
						*end = 0;
					for (char *p = value; *p; p++)
						if ((unsigned char)*p < 32)
							*p = ' ';
					size_t len = strnlen(value, sizeof(y->title) - 1);
					while (len && ((unsigned char)value[len] & 0xc0) == 0x80)
						len--;
					value[len] = 0;
					if (strcmp(y->title, value)) {
						strcpy(y->title, value);
						y->changed = true;
					}
				}
				y->meta_used = 0;
				y->audio_left = y->interval;
			}
		} else if (y->audio_left == 0) {
			unsigned length = (unsigned)buf[pos++] * 16;
			y->meta_left = length;
			y->meta_used = 0;
			if (!length)
				y->audio_left = y->interval;
		} else {
			size_t take = n - pos;
			if (take > y->audio_left)
				take = y->audio_left;
			if (take) {
				memmove(buf + out, buf + pos, take);
				pos += take;
				out += take;
				y->audio_left -= (unsigned)take;
			}
		}
	}
	return out;
}

static size_t first_frame(const uint8_t *p, size_t n, struct audiod_feed_info *info) {
	for (size_t i = 0; i + 8 < n; i++) {
		struct tags_mpeg_frame f, g;
		if (p[i] == 255 && tags_mpeg_frame(p + i, &f) && f.layer == 3 &&
		    i + f.frame_len + 4 < n && tags_mpeg_frame(p + i + f.frame_len, &g) &&
		    g.layer == 3 && g.sample_rate == f.sample_rate) {
			*info = (struct audiod_feed_info){
			        .format = TAGS_FMT_MP3, .channels = f.channels,
			        .sample_rate = f.sample_rate, .bitrate = f.bitrate * 1000};
			return i;
		}
		struct tags_adts_frame a, b;
		if (p[i] == 255 && tags_adts_frame(p + i, &a) &&
		    i + a.frame_len + 7 < n && tags_adts_frame(p + i + a.frame_len, &b) &&
		    a.sample_rate == b.sample_rate) {
			*info = (struct audiod_feed_info){
			        .format = TAGS_FMT_AAC, .channels = a.channels,
			        .sample_rate = a.sample_rate};
			return i;
		}
	}
	return n;
}

static int feed_put(struct audiod_feed *feed, const void *data, size_t n, unsigned ticket) {
	while (current(ticket)) {
		int rc = audiod_feed_put(feed, NULL, 0, data, n);
		if (rc != -EAGAIN)
			return rc;
		usleep(20000);
	}
	return -EPIPE;
}

static int play(unsigned ticket, const char *url) {
	struct reader reader;
	uint8_t *pending = malloc(65536);
	struct audiod_feed *feed = NULL;
	uint8_t buf[16384];
	size_t used = 0;
	uint32_t track = 0;
	unsigned long long speed_at = monotonic_ms();
	unsigned long long speed_bytes = 0;
	unsigned long long started = monotonic_ms();
	bool playing = false;
	unsigned prebuffer = 0;
	printf("stream: open %s\n", url);
	int rc = reader_open(&reader, url, ticket);
	if (rc || !pending) {
		if (!pending && !rc)
			rc = -ENOMEM;
		if (rc)
			conn_close(&reader.conn);
		free(pending);
		printf("stream: open failed rc=%d after %u ms\n", rc,
		        (unsigned)(monotonic_ms() - started));
		return rc;
	}
	for (;;) {
		if (!current(ticket)) {
			rc = -EPIPE;
			break;
		}
		int n = conn_read(&reader.conn, buf, sizeof(buf));
		if (n <= 0) {
			rc = n < 0 ? n : -ENODATA;
			break;
		}
		size_t audio = icy_audio(&reader.icy, buf, (size_t)n);
		if (reader.icy.changed)
			update_tags(ticket, reader.icy.title);
		if (!audio)
			continue;
		speed_bytes += audio;
		unsigned long long now = monotonic_ms();
		if (now - speed_at >= 1000) {
			unsigned net_bps = (unsigned)(speed_bytes * 1000ull / (now - speed_at));
			pthread_mutex_lock(&lock);
			if (generation == ticket) {
				state.net_bps = net_bps;
				state.net_at_ms = (unsigned)now;
			}
			pthread_mutex_unlock(&lock);
			speed_at = now;
			speed_bytes = 0;
		}
		if (!feed) {
			if (used + audio > 65536) {
				rc = -ENOTSUP;
				break;
			}
			memcpy(pending + used, buf, audio);
			used += audio;
			if (used < 4096)
				continue;
			struct audiod_feed_info info;
			size_t skip = first_frame(pending, used, &info);
			if (skip == used)
				continue;
			feed = audiod_feed_create(FEED_CAP, &info);
			if (!feed) {
				rc = -ENOMEM;
				break;
			}
			pthread_mutex_lock(&lock);
			if (generation == ticket) {
				active_feed = feed;
				state.buffer_cap = FEED_CAP;
				if (info.bitrate)
					state.bitrate_bps = info.bitrate;
				state.sample_rate = info.sample_rate;
				state.channels = info.channels;
				state.net_bps = 0;
				state.net_at_ms = 0;
			}
			pthread_mutex_unlock(&lock);
			rc = feed_put(feed, pending + skip, used - skip, ticket);
			if (rc)
				break;
			used = 0;
			/* Hold the decoder until about two seconds of audio is in the feed. */
			prebuffer = info.bitrate ? (unsigned)((uint64_t)info.bitrate * 2u / 8u) : 64u * 1024u;
			if (prebuffer < 16384u)
				prebuffer = 16384u;
			unsigned room = FEED_CAP - AUDIOD_FEED_BACK - AUDIOD_FEED_LOOKAHEAD;
			if (prebuffer > room)
				prebuffer = room;
		} else {
			rc = feed_put(feed, buf, audio, ticket);
			if (rc)
				break;
		}
		if (!playing && feed && audiod_feed_queued(feed) >= prebuffer) {
			struct audiod_msg m = {.u.feed = {.feed = (uintptr_t)feed, .play = 1}};
			struct audiod_status st = {0};
			rc = sdk_audio_call(AUDIOD_REQ_FEED, &m, sizeof(m.u.feed), &st);
			if (rc)
				break;
			track = st.track;
			playing = true;
			speed_at = monotonic_ms();
			speed_bytes = 0;
			phase(ticket, STREAM_PLAYING, 0);
		}
	}
	if (feed) {
		pthread_mutex_lock(&lock);
		if (active_feed == feed)
			active_feed = NULL;
		pthread_mutex_unlock(&lock);
		audiod_feed_abort(feed);
	}
	if (track) {
		struct audiod_status st;
		/* Current audiod has STOP (the current track), not the old stop-by-track.
		   Stop only if the stream's track is still the current one. */
		if (!sdk_audio_call(AUDIOD_REQ_STATUS, NULL, 0, &st) && st.track == track)
			sdk_audio_call(AUDIOD_REQ_STOP, NULL, 0, NULL);
	}
	if (feed)
		audiod_feed_unref(feed);
	conn_close(&reader.conn);
	free(pending);
	printf("stream: end rc=%d after %u ms\n", rc, (unsigned)(monotonic_ms() - started));
	return rc == -EPIPE ? 0 : rc;
}

static bool retry_wait(unsigned ticket, unsigned ms) {
	while (ms) {
		if (!current(ticket))
			return false;
		unsigned step = ms > 200 ? 200 : ms;
		usleep(step * 1000u);
		ms -= step;
	}
	return current(ticket);
}

static void *worker(void *unused) {
	(void)unused;
	unsigned seen = 0;
	for (;;) {
		pthread_mutex_lock(&lock);
		while (generation == seen)
			pthread_cond_wait(&wake, &lock);
		seen = generation;
		char url[URL_MAX];
		snprintf(url, sizeof(url), "%s", source);
		pthread_mutex_unlock(&lock);
		if (!url[0])
			continue;
		unsigned delay = 1000;
		for (;;) {
			if (!current(seen))
				break;
			unsigned long long started = monotonic_ms();
			int rc = play(seen, url);
			(void)rc;
			if (!current(seen))
				break;
			pthread_mutex_lock(&lock);
			if (generation == seen) {
				state.buffer_bytes = 0;
				state.bitrate_bps = 0;
				state.net_bps = 0;
				state.net_at_ms = 0;
				state.sample_rate = 0;
				state.channels = 0;
			}
			pthread_mutex_unlock(&lock);
			if (monotonic_ms() - started >= 30000)
				delay = 1000;
			unsigned wait = delay;
			if (delay < 15000)
				delay = delay > 7500 ? 15000 : delay * 2;
			phase(seen, STREAM_FAILED, rc);
			printf("stream: failed rc=%d, retry in %u ms\n", rc, wait);
			if (!retry_wait(seen, wait))
				break;
			phase(seen, STREAM_BUFFERING, 0);
		}
	}
	return NULL;
}

static void wake_worker(void) {
	generation++;
	if (!generation)
		generation++;
	pthread_cond_broadcast(&wake);
}

static void select_track(unsigned index) {
	if (!queue || index >= state.count)
		return;
	state.index = index;
	snprintf(source, sizeof(source), "%s", queue[index].url);
	snprintf(state.station, sizeof(state.station), "%s", queue[index].title);
	snprintf(state.title, sizeof(state.title), "%s", queue[index].title);
	snprintf(state.artist, sizeof(state.artist), "%s", queue[index].artist);
	snprintf(state.album, sizeof(state.album), "%s", queue[index].album);
	state.error = 0;
	state.phase = STREAM_BUFFERING;
	state.buffer_bytes = 0;
	state.buffer_cap = FEED_CAP;
	state.bitrate_bps = 0;
	state.net_bps = 0;
	state.net_at_ms = 0;
	state.sample_rate = 0;
	state.channels = 0;
	wake_worker();
}

static int play_queue(const char *owner, struct fw89_session_item *items, unsigned count,
        unsigned index) {
	pthread_mutex_lock(&lock);
	if (!started) {
		pthread_attr_t attr;
		pthread_t thread;
		pthread_attr_init(&attr);
		pthread_attr_setstacksize(&attr, STREAM_STACK);
		int rc = pthread_create(&thread, &attr, worker, NULL);
		pthread_attr_destroy(&attr);
		if (rc) {
			pthread_mutex_unlock(&lock);
			free(items);
			return -rc;
		}
		pthread_detach(thread);
		started = true;
	}
	if (!queue)
		sdk_audio_call(AUDIOD_REQ_PAUSE, NULL, 0, NULL);
	free(queue);
	queue = items;
	snprintf(state.owner, sizeof(state.owner), "%s", owner);
	state.count = count;
	select_track(index);
	pthread_mutex_unlock(&lock);
	return 0;
}

struct fw89_stream_state fw89_stream_status(void) {
	pthread_mutex_lock(&lock);
	struct fw89_stream_state out = state;
	if (active_feed)
		out.buffer_bytes = (unsigned)audiod_feed_queued(active_feed);
	if (out.net_bps && (unsigned)monotonic_ms() - out.net_at_ms > 1500u)
		out.net_bps = 0;
	pthread_mutex_unlock(&lock);
	return out;
}

int fw89_stream_play(const char *owner, const char *url, const char *title) {
	if (!owner_ok(owner) || !url || !url_ok(url) || !title)
		return -EINVAL;
	struct fw89_session_item *item = calloc(1, sizeof(*item));
	if (!item)
		return -ENOMEM;
	snprintf(item->url, sizeof(item->url), "%s", url);
	snprintf(item->title, sizeof(item->title), "%s", title);
	return play_queue(owner, item, 1, 0);
}

int fw89_stream_play_queue(const char *owner, const struct fw89_session_item *items,
        unsigned count, unsigned index) {
	if (!owner_ok(owner) || !items || !count || count > FW89_SESSION_LIMIT || index >= count)
		return -EINVAL;
	for (unsigned i = 0; i < count; i++) {
		const struct fw89_session_item *e = &items[i];
		if (!memchr(e->url, 0, sizeof(e->url)) || !url_ok(e->url) ||
		    !memchr(e->title, 0, sizeof(e->title)) || !e->title[0] ||
		    !memchr(e->artist, 0, sizeof(e->artist)) ||
		    !memchr(e->album, 0, sizeof(e->album)))
			return -EINVAL;
	}
	struct fw89_session_item *copy = malloc(count * sizeof(*copy));
	if (!copy)
		return -ENOMEM;
	memcpy(copy, items, count * sizeof(*copy));
	return play_queue(owner, copy, count, index);
}

int fw89_stream_queue_item(const char *owner, unsigned index, struct fw89_session_item *out) {
	pthread_mutex_lock(&lock);
	bool found = queue && owner && out && !strcmp(owner, state.owner) && index < state.count;
	if (found)
		*out = queue[index];
	pthread_mutex_unlock(&lock);
	return found ? 0 : -ENOENT;
}

int fw89_stream_jump(const char *owner, unsigned index) {
	pthread_mutex_lock(&lock);
	bool found = queue && owner && !strcmp(owner, state.owner) && index < state.count;
	if (found)
		select_track(index);
	pthread_mutex_unlock(&lock);
	return found ? 0 : -ENOENT;
}

static void clear_session(void) {
	free(queue);
	queue = NULL;
	memset(&state, 0, sizeof(state));
	source[0] = 0;
	wake_worker();
}

int fw89_stream_command(enum fw89_stream_command cmd) {
	pthread_mutex_lock(&lock);
	int rc = 0;
	if (!queue)
		rc = -ENODEV;
	else if (cmd == FW89_STREAM_STOP)
		clear_session();
	else if (cmd == FW89_STREAM_NEXT || cmd == FW89_STREAM_PREVIOUS) {
		if (state.count > 1)
			select_track((state.index + (cmd == FW89_STREAM_NEXT ? 1 : state.count - 1)) %
			             state.count);
	} else if (cmd == FW89_STREAM_PAUSE || cmd == FW89_STREAM_RESUME ||
	           cmd == FW89_STREAM_TOGGLE) {
		bool playing = state.phase == STREAM_BUFFERING || state.phase == STREAM_PLAYING;
		if (playing && cmd != FW89_STREAM_RESUME) {
			source[0] = 0;
			state.phase = STREAM_PAUSED;
			wake_worker();
		} else if (!playing && cmd != FW89_STREAM_PAUSE) {
			select_track(state.index);
		}
	} else {
		rc = -EINVAL;
	}
	pthread_mutex_unlock(&lock);
	return rc;
}

void fw89_stream_refresh_queue(const char *owner) {
	(void)owner;
}

void fw89_stream_stop(const char *owner) {
	pthread_mutex_lock(&lock);
	if (queue && owner && !strcmp(state.owner, owner))
		clear_session();
	pthread_mutex_unlock(&lock);
}

bool fw89_stream_release(void) {
	pthread_mutex_lock(&lock);
	bool active = queue != NULL;
	if (active)
		clear_session();
	pthread_mutex_unlock(&lock);
	return active;
}
