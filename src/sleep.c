#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <systemd/sd-bus.h>
#include <unistd.h>
#include <wlr/types/wlr_output.h>

#include "lid.h"
#include "lock.h"
#include "outputs.h"
#include "server.h"
#include "sleep.h"
#include "status.h"

#define LOGIN1 "org.freedesktop.login1"
#define LOGIN1_PATH "/org/freedesktop/login1"
#define LOGIN1_MANAGER "org.freedesktop.login1.Manager"

static sd_bus *bus;
static int lid_fd = -1, sleep_fd = -1;
static struct wl_event_source *bus_source;

static int inhibit(const char *what, const char *mode) {
	sd_bus_error e = SD_BUS_ERROR_NULL;
	sd_bus_message *m = NULL;
	int fd = -1;
	if (bus &&
	    sd_bus_call_method(bus, LOGIN1, LOGIN1_PATH, LOGIN1_MANAGER, "Inhibit",
	                       &e, &m, "ssss", what, "tundra-borealis",
	                       "borealis locks before sleeping", mode) >= 0 &&
	    sd_bus_message_read(m, "h", &fd) >= 0)
		fd = fcntl(fd, F_DUPFD_CLOEXEC, 3);
	else
		fd = -1;
	if (fd < 0)
		fprintf(stderr, "logind: no %s inhibitor\n", what);
	sd_bus_error_free(&e);
	sd_bus_message_unref(m);
	return fd;
}

static void suspend(struct server *s) {
	s->suspends++;
#ifndef TUNDRA_BOREALIS_TEST
	if (bus &&
	    sd_bus_call_method_async(bus, NULL, LOGIN1, LOGIN1_PATH, LOGIN1_MANAGER,
	                             "Suspend", NULL, NULL, "b", 0) >= 0)
		sd_bus_flush(bus);
	else
		fprintf(stderr, "logind: cannot suspend\n");
#endif
}

static void release(struct server *s) {
	s->releases++;
	if (sleep_fd >= 0)
		close(sleep_fd);
	sleep_fd = -1;
}

static int prepare(sd_bus_message *m, void *data, sd_bus_error *e) {
	int going;
	(void)e;
	if (sd_bus_message_read(m, "b", &going) >= 0)
		sleep_prepare(data, going);
	return 0;
}

static int on_bus(int fd, uint32_t mask, void *data) {
	(void)fd, (void)mask, (void)data;
	while (sd_bus_process(bus, NULL) > 0)
		;
	return 0;
}

int sleep_init(struct server *s) {
	s->lid_mode = LID_SUSPEND;
	if (s->entry)
		return 0;
#ifdef TUNDRA_BOREALIS_TEST
	(void)prepare;
	(void)on_bus;
	return 0;
#else
	if (getenv("WAYLAND_DISPLAY")) {
		fprintf(stderr, "logind: inside another compositor; the lid is left "
		                "to it\n");
		return 0;
	}
	if (sd_bus_open_system(&bus) < 0) {
		fprintf(stderr, "logind: no system bus; the lid is left to it\n");
		bus = NULL;
		return 0;
	}
	lid_fd = inhibit("handle-lid-switch", "block");
	sleep_fd = inhibit("sleep", "delay");
	if (sd_bus_match_signal(bus, NULL, LOGIN1, LOGIN1_PATH, LOGIN1_MANAGER,
	                        "PrepareForSleep", prepare, s) < 0)
		fprintf(stderr, "logind: cannot hear the sleep\n");
	bus_source =
	    wl_event_loop_add_fd(wl_display_get_event_loop(s->display),
	                         sd_bus_get_fd(bus), WL_EVENT_READABLE, on_bus, s);
	on_bus(0, 0, s);
	return 0;
#endif
}

void sleep_finish(struct server *s) {
	(void)s;
	if (bus_source)
		wl_event_source_remove(bus_source);
	bus_source = NULL;
	if (lid_fd >= 0)
		close(lid_fd);
	if (sleep_fd >= 0)
		close(sleep_fd);
	lid_fd = sleep_fd = -1;
	bus = sd_bus_flush_close_unref(bus);
}

static void inner(struct server *s, int on) {
	struct wlr_output *o = outputs_panel(s);
	if (!o || o->enabled == on)
		return;
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	wlr_output_state_set_enabled(&st, on);
	if (!wlr_output_commit_state(o, &st))
		fprintf(stderr, "%s: cannot turn it %s\n", o->name, on ? "on" : "off");
	wlr_output_state_finish(&st);
	outputs_apply(s);
	server_arrange_all(s);
	lock_cover(s);
}

static int shown(struct server *s) {
	return (s->locked && s->lock_shown) || !lock_available();
}

void sleep_lid(struct server *s, int closed) {
	if (s->entry)
		return;
	unsigned int a =
	    closed ? lid_closed(s->lid_mode, outputs_external(s)) : lid_opened();
	if (a & LID_INNER_OFF)
		inner(s, 0);
	if (a & LID_INNER_ON)
		inner(s, 1);
	if ((a & LID_SLEEP) && shown(s))
		suspend(s);
	else if (a & LID_SLEEP)
		s->sleep_after_lock = 1;
	if (a & LID_LOCK)
		lock_begin(s, 1);
}

void sleep_toggle(struct server *s) {
	s->lid_mode = s->lid_mode == LID_SUSPEND ? LID_SCREEN : LID_SUSPEND;
	status_update(s);
}

void sleep_prepare(struct server *s, int going) {
	if (!going) {
		if (sleep_fd < 0 && bus)
			sleep_fd = inhibit("sleep", "delay");
		return;
	}
	if (shown(s)) {
		release(s);
		return;
	}
	s->release_after_lock = 1;
	lock_begin(s, 1);
}

void sleep_locked(struct server *s) {
	s->lock_shown = 1;
	if (s->release_after_lock) {
		s->release_after_lock = 0;
		release(s);
	}
	if (s->sleep_after_lock) {
		s->sleep_after_lock = 0;
		suspend(s);
	}
}
