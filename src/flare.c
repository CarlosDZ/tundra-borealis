#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "fixed.h"
#include "flare.h"
#include "header.h"
#include "input.h"
#include "outputs.h"
#include "server.h"
#include "spawn.h"
#include "tundra-flare-v1-protocol.h"
#include "xdg.h"

#define FLARE_PROGRAM "/usr/bin/tundra-flare"

struct overlay {
	struct wl_list link;
	struct server *server;
	struct wlr_layer_surface_v1 *ls;
	struct wlr_scene_layer_surface_v1 *scene;
	struct wl_listener map, unmap, commit, destroy;
};

static const char *command(void) {
#ifdef TUNDRA_BOREALIS_TEST
	const char *c = getenv("TUNDRA_BOREALIS_FLARE");
	if (c && *c)
		return c;
#endif
	return FLARE_PROGRAM;
}

static int available(void) {
	char program[256];
	const char *c = command();
	size_t n = strcspn(c, " ");
	if (n >= sizeof(program))
		return 0;
	memcpy(program, c, n);
	program[n] = '\0';
	return access(program, X_OK) == 0;
}

static uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static void arrange(struct overlay *o) {
	struct wlr_box full;
	wlr_output_layout_get_box(o->server->output_layout, o->ls->output, &full);
	if (full.width <= 0 || full.height <= 0)
		return;
	int top = header_height(outputs_header(o->server, o->ls->output)) + XDG_GAP;
	struct wlr_box below = {full.x, full.y + top, full.width - HEAD_SIDE,
	                        full.height - top};
	if (below.width <= 0 || below.height <= 0)
		below = full;
	wlr_scene_layer_surface_v1_configure(o->scene, &below, &below);
}

static void refocus(struct server *s) { input_focus(s, 0); }

static void overlay_map(struct wl_listener *l, void *data) {
	struct overlay *o = wl_container_of(l, o, map);
	(void)data;
	refocus(o->server);
}

static void overlay_unmap(struct wl_listener *l, void *data) {
	struct overlay *o = wl_container_of(l, o, unmap);
	(void)data;
	refocus(o->server);
}

static void overlay_commit(struct wl_listener *l, void *data) {
	struct overlay *o = wl_container_of(l, o, commit);
	(void)data;
	if (o->ls->initial_commit || o->ls->current.committed)
		arrange(o);
	refocus(o->server);
}

static void overlay_destroy(struct wl_listener *l, void *data) {
	struct overlay *o = wl_container_of(l, o, destroy);
	struct server *s = o->server;
	(void)data;
	wl_list_remove(&o->map.link);
	wl_list_remove(&o->unmap.link);
	wl_list_remove(&o->commit.link);
	wl_list_remove(&o->destroy.link);
	wl_list_remove(&o->link);
	free(o);
	if (!s->stopping)
		refocus(s);
}

static void new_layer(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, flare_new_layer);
	struct wlr_layer_surface_v1 *ls = data;
	if (!s->flare || wl_resource_get_client(ls->resource) != s->flare ||
	    ls->pending.layer != ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY) {
		wlr_layer_surface_v1_destroy(ls);
		return;
	}
	if (!ls->output)
		ls->output = outputs_main(s);
	struct overlay *o = ls->output ? calloc(1, sizeof(*o)) : NULL;
	if (o)
		o->scene = wlr_scene_layer_surface_v1_create(s->flare_tree, ls);
	if (!o || !o->scene) {
		free(o);
		wlr_layer_surface_v1_destroy(ls);
		return;
	}
	o->server = s;
	o->ls = ls;
	o->map.notify = overlay_map;
	wl_signal_add(&ls->surface->events.map, &o->map);
	o->unmap.notify = overlay_unmap;
	wl_signal_add(&ls->surface->events.unmap, &o->unmap);
	o->commit.notify = overlay_commit;
	wl_signal_add(&ls->surface->events.commit, &o->commit);
	o->destroy.notify = overlay_destroy;
	wl_signal_add(&ls->events.destroy, &o->destroy);
	wl_list_insert(&s->flare_overlays, &o->link);
}

static void resource_destroy(struct wl_resource *r) {
	struct server *s = wl_resource_get_user_data(r);
	if (s && s->flare_res == r)
		s->flare_res = NULL;
}

static void request_destroy(struct wl_client *c, struct wl_resource *r) {
	(void)c;
	wl_resource_destroy(r);
}

static const struct tundra_flare_v1_interface flare_impl = {request_destroy};

static void flare_bind(struct wl_client *client, void *data, uint32_t version,
                       uint32_t id) {
	struct server *s = data;
	struct wl_resource *r = wl_resource_create(
	    client, &tundra_flare_v1_interface, (int)version, id);
	if (!r) {
		wl_client_post_no_memory(client);
		return;
	}
	if (client != s->flare) {
		wl_resource_set_implementation(r, &flare_impl, NULL, NULL);
		return;
	}
	wl_resource_set_implementation(r, &flare_impl, s, resource_destroy);
	s->flare_res = r;
	tundra_flare_v1_send_locked(r, s->locked ? 1 : 0);
}

static void launch(struct server *s);

static void relaunch(void *data) {
	struct server *s = data;
	s->flare_restart = NULL;
	launch(s);
}

static void flare_gone(struct wl_listener *l, void *data) {
	struct server *s = wl_container_of(l, s, flare_gone);
	(void)data;
	wl_list_remove(&s->flare_gone.link);
	wl_list_init(&s->flare_gone.link);
	s->flare = NULL;
	s->flare_res = NULL;
	if (s->stopping)
		return;
	if (fixed_died(&s->flare_deaths, now_ms())) {
		if (!s->flare_restart)
			s->flare_restart = wl_event_loop_add_idle(
			    wl_display_get_event_loop(s->display), relaunch, s);
		return;
	}
	fprintf(stderr, "tundra-flare keeps dying: no more notices\n");
}

static void launch(struct server *s) {
	int sv[2];
	if (s->flare || s->stopping)
		return;
	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) < 0) {
		perror("socketpair error");
		return;
	}
	s->flare = wl_client_create(s->display, sv[0]);
	if (!s->flare) {
		fprintf(stderr, "cannot make the connection of tundra-flare\n");
		close(sv[0]);
		close(sv[1]);
		return;
	}
	s->flare_gone.notify = flare_gone;
	wl_client_add_destroy_listener(s->flare, &s->flare_gone);
	s->flare_runs++;
	if (spawn(command(), sv[1]) < 0)
		fprintf(stderr, "cannot start tundra-flare\n");
	close(sv[1]);
}

int flare_init(struct server *s) {
	wl_list_init(&s->flare_overlays);
	wl_list_init(&s->flare_gone.link);
	wl_list_init(&s->flare_new_layer.link);
	s->flare_tree = wlr_scene_tree_create(&s->scene->tree);
	s->layer_shell = wlr_layer_shell_v1_create(s->display, 4);
	s->flare_global = wl_global_create(s->display, &tundra_flare_v1_interface,
	                                   1, s, flare_bind);
	if (!s->flare_tree || !s->layer_shell || !s->flare_global) {
		fprintf(stderr, "cannot create the overlay of tundra-flare\n");
		return -1;
	}
	s->flare_new_layer.notify = new_layer;
	wl_signal_add(&s->layer_shell->events.new_surface, &s->flare_new_layer);
	return 0;
}

void flare_finish(struct server *s) {
	wl_list_remove(&s->flare_new_layer.link);
	wl_list_init(&s->flare_new_layer.link);
	wl_list_remove(&s->flare_gone.link);
	wl_list_init(&s->flare_gone.link);
	if (s->flare_restart)
		wl_event_source_remove(s->flare_restart);
	s->flare_restart = NULL;
}

void flare_start(struct server *s) {
	if (s->entry)
		return;
	if (!available()) {
		fprintf(stderr, "no tundra-flare: no notices\n");
		return;
	}
	launch(s);
}

void flare_attend(struct server *s) {
	if (s->flare_res)
		tundra_flare_v1_send_attend(s->flare_res);
}

void flare_locked(struct server *s, int locked) {
	if (s->flare_res)
		tundra_flare_v1_send_locked(s->flare_res, locked ? 1 : 0);
}

void flare_output_gone(struct server *s, struct wlr_output *out) {
	struct overlay *o, *tmp;
	wl_list_for_each_safe(o, tmp, &s->flare_overlays, link) {
		if (o->ls->output == out)
			wlr_layer_surface_v1_destroy(o->ls);
	}
}

struct wlr_surface *flare_keyboard(struct server *s) {
	struct overlay *o;
	if (s->locked)
		return NULL;
	wl_list_for_each(o, &s->flare_overlays, link) {
		if (o->ls->surface->mapped &&
		    o->ls->current.keyboard_interactive ==
		        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE)
			return o->ls->surface;
	}
	return NULL;
}

int flare_at(struct server *s, int *right, int *top) {
	struct overlay *o;
	wl_list_for_each(o, &s->flare_overlays, link) {
		if (!o->ls->surface->mapped)
			continue;
		*right = o->scene->tree->node.x + o->ls->current.actual_width;
		*top = o->scene->tree->node.y;
		return 0;
	}
	return -1;
}

int flare_surfaces(struct server *s) {
	struct overlay *o;
	int n = 0;
	wl_list_for_each(o, &s->flare_overlays, link) n += o->ls->surface->mapped;
	return n;
}
