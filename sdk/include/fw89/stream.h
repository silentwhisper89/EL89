/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <fw89/package_media.h>
enum fw89_stream_phase {
	STREAM_OFF,
	STREAM_BUFFERING,
	STREAM_PLAYING,
	STREAM_FAILED,
	STREAM_PAUSED
};
#define FW89_STRUCT_V_STREAM_STATE 1
struct fw89_stream_state {
	char owner[32], title[128], artist[128], album[128], station[128];
	unsigned index, count;
	enum fw89_stream_phase phase;
	int error;
	unsigned buffer_bytes, buffer_cap;
	unsigned bitrate_bps, net_bps;
	unsigned net_at_ms;
	unsigned sample_rate, channels;
};
enum fw89_stream_command {
	FW89_STREAM_TOGGLE, FW89_STREAM_PAUSE, FW89_STREAM_RESUME,
	FW89_STREAM_NEXT, FW89_STREAM_PREVIOUS, FW89_STREAM_STOP
};
struct fw89_stream_state fw89_stream_status(void);
int fw89_stream_play(const char *owner, const char *url, const char *title);
/* Start playback from a copied queue supplied by a built-in app. */
int fw89_stream_play_queue(const char *owner, const struct fw89_session_item *items,
        unsigned count, unsigned index);
int fw89_stream_queue_item(const char *owner, unsigned index, struct fw89_session_item *out);
int fw89_stream_jump(const char *owner, unsigned index);
int fw89_stream_command(enum fw89_stream_command cmd);
void fw89_stream_refresh_queue(const char *owner);
void fw89_stream_stop(const char *owner);
bool fw89_stream_release(void);
