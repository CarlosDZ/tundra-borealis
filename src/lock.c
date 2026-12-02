#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>

#include "colors.h"
#include "flare.h"
#include "input.h"
#include "lock.h"
#include "server.h"
#include "sleep.h"
#include "spawn.h"

#define LOCK_PROGRAM "/usr/libexec/tundra-icegate/screen"
#define LOCK_COMMAND LOCK_PROGRAM " lock"
#define RELOCK_MS 500

static const char *command(void) {
#ifdef TUNDRA_BOREALIS_TEST
	const char *c = getenv("TUNDRA_BOREALIS_LOCK");
	if (c && *c)
		return c;
#endif
	return LOCK_COMMAND;
}

void lock_cover(struct server *s) {
	if (!s->lock_tree)
		return;
	struct wlr_box box;
	float bg[4];
	wlr_output_layout_get_box(s->output_layout, NULL, &box);
	colors_rgba(s->colors.background, bg);
	wlr_scene_rect_set_color(s->lock_cover, bg);
	wlr_scene_node_set_position(&s->lock_cover->node, box.x, box.y);
	wlr_scene_rect_set_size(s->lock_cover, box.width, box.height);
	wlr_scene_node_set_enabled(&s->lock_tree->node, s->locked);
	if (s->locked)
		wlr_scene_node_raise_to_top(&s->lock_tree->node);
}

static void focus_surface(struct server *s, struct wlr_surface *surface) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(s->seat);
	if (kb)
		wlr_seat_keyboard_notify_enter(s->seat, surface, kb->keycodes,
		                               kb->num_keycodes, &kb->modifiers);
	else
		wlr_seat_keyboard_notify_enter(s->seat, surface, NULL, 0, NULL);
}

void lock_focus(struct server *s) {
	struct wlr_session_lock_surface_v1 *ls;
	if (s->lock)
		wl_list_for_each(ls, &s->lock->surfaces, link) {
			focus_surface(s, ls->surface);
			return;
		}
	wlr_seat_keyboard_notify_clear_focus(s->seat);
}

static void locker_gone(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, locker_gone);
	(void)data;
	wl_list_remove(&s->locker_gone.link);
	wl_list_init(&s->locker_gone.link);
	s->locker = NULL;
	if (s->locked && !s->stopping)
		wl_event_source_timer_update(s->relock, RELOCK_MS);
}

int lock_available(void) {
	char program[256];
	const char *c = command();
	size_t n = strcspn(c, " ");
	if (n >= sizeof(program))
		return 0;
	memcpy(program, c, n);
	program[n] = '\0';
	return access(program, X_OK) == 0;
}

void lock_start(struct server *s) {
	int sv[2];
	if (s->locker || s->entry)
		return;
	if (!s->locked && !lock_available()) {
		fprintf(stderr, "no lock screen: the session is not locked\n");
		return;
	}
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) {
		perror("socketpair error");
		return;
	}
	s->locker = wl_client_create(s->display, sv[0]);
	if (!s->locker) {
		fprintf(stderr, "cannot make the connection of the lock\n");
		close(sv[0]);
		close(sv[1]);
		return;
	}
	s->locker_gone.notify = locker_gone;
	wl_client_add_destroy_listener(s->locker, &s->locker_gone);
	if (spawn(command(), sv[1]) < 0)
		fprintf(stderr, "cannot start the lock\n");
	close(sv[1]);
}

static int relock(void *data) {
	struct server *s = data;
	if (s->locked && !s->lock)
		lock_start(s);
	return 0;
}

static void new_surface(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, lock_new_surface);
	struct wlr_session_lock_surface_v1 *ls = data;
	struct wlr_box box;
	wlr_output_layout_get_box(s->output_layout, ls->output, &box);
	wlr_session_lock_surface_v1_configure(ls, (uint32_t)box.width,
	                                      (uint32_t)box.height);
	struct wlr_scene_tree *t =
	    wlr_scene_subsurface_tree_create(s->lock_tree, ls->surface);
	if (t)
		wlr_scene_node_set_position(&t->node, box.x, box.y);
	focus_surface(s, ls->surface);
	if (!s->lock_shown)
		sleep_locked(s);
}

static void drop_lock(struct server *s) {
	wl_list_remove(&s->lock_unlock.link);
	wl_list_remove(&s->lock_destroy.link);
	wl_list_remove(&s->lock_new_surface.link);
	wl_list_init(&s->lock_unlock.link);
	wl_list_init(&s->lock_destroy.link);
	wl_list_init(&s->lock_new_surface.link);
	s->lock = NULL;
	s->lock_shown = 0;
}

static void unlock(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, lock_unlock);
	(void)data;
	drop_lock(s);
	s->locked = 0;
	flare_locked(s, 0);
	lock_cover(s);
	input_focus(s, 0);
}

static void lock_gone(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, lock_destroy);
	(void)data;
	drop_lock(s);
	wlr_seat_keyboard_notify_clear_focus(s->seat);
	if (s->locked && !s->locker && !s->stopping)
		wl_event_source_timer_update(s->relock, RELOCK_MS);
}

static void new_lock(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, new_lock);
	struct wlr_session_lock_v1 *lock = data;
	if (s->lock) {
		wlr_session_lock_v1_destroy(lock);
		return;
	}
	s->lock = lock;
	s->locked = 1;
	flare_locked(s, 1);
	s->lock_unlock.notify = unlock;
	wl_signal_add(&lock->events.unlock, &s->lock_unlock);
	s->lock_destroy.notify = lock_gone;
	wl_signal_add(&lock->events.destroy, &s->lock_destroy);
	s->lock_new_surface.notify = new_surface;
	wl_signal_add(&lock->events.new_surface, &s->lock_new_surface);
	lock_cover(s);
	wlr_seat_keyboard_notify_clear_focus(s->seat);
	wlr_seat_pointer_notify_clear_focus(s->seat);
	wlr_session_lock_v1_send_locked(lock);
}

int lock_init(struct server *s) {
	float bg[4] = {0, 0, 0, 1};
	wl_list_init(&s->new_lock.link);
	wl_list_init(&s->lock_unlock.link);
	wl_list_init(&s->lock_destroy.link);
	wl_list_init(&s->lock_new_surface.link);
	wl_list_init(&s->locker_gone.link);
	s->lock_tree = wlr_scene_tree_create(&s->scene->tree);
	s->lock_cover =
	    s->lock_tree ? wlr_scene_rect_create(s->lock_tree, 0, 0, bg) : NULL;
	s->lock_mgr = wlr_session_lock_manager_v1_create(s->display);
	s->relock = wl_event_loop_add_timer(wl_display_get_event_loop(s->display),
	                                    relock, s);
	if (!s->lock_tree || !s->lock_cover || !s->lock_mgr || !s->relock) {
		fprintf(stderr, "cannot create the lock\n");
		return -1;
	}
	wlr_scene_node_set_enabled(&s->lock_tree->node, false);
	s->new_lock.notify = new_lock;
	wl_signal_add(&s->lock_mgr->events.new_lock, &s->new_lock);
	return 0;
}

void lock_finish(struct server *s) {
	if (s->relock)
		wl_event_source_remove(s->relock);
	s->relock = NULL;
	wl_list_remove(&s->new_lock.link);
	wl_list_init(&s->new_lock.link);
}
