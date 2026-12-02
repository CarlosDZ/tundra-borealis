#ifndef TUNDRA_STATUS_H
#define TUNDRA_STATUS_H

#include <stdint.h>

#include "art.h"
#include "glyphs.h"
#include "head.h"
#include "power.h"

struct server;
struct wl_event_source;

struct status {
	struct power power;
	struct art battery, brightness, lid, font, cells;
	struct glyphs glyphs;
	const char *battery_state, *brightness_state, *lid_state;
	struct head_num num[HEAD_IND];
	double num_at[HEAD_IND];
	unsigned int drawn;
	int uevent_fd;
	struct wl_event_source *uevent_source, *frame_timer;
};

int status_init(struct server *s);
void status_finish(struct server *s);

void status_update(struct server *s);

void status_theme(struct server *s);

uint64_t status_now(void);

#endif
