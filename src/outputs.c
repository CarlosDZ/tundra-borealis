#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wlr/backend.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "flare.h"
#include "header.h"
#include "lock.h"
#include "outputs.h"
#include "pixbuf.h"
#include "server.h"
#include "views.h"
#include "xdg.h"

struct output {
	struct wl_list link;
	struct server *server;
	struct wlr_output *wlr_output;
	struct wlr_scene_buffer *background;
	struct pixbuf *bg[2];
	int bg_on, bg_w, bg_h;
	struct header *header;
	int in_layout;
	struct wl_listener frame, request_state, destroy;
};

static int is_panel(struct wlr_output *o) {
	return strncmp(o->name, "eDP", 3) == 0 || strncmp(o->name, "LVDS", 4) == 0;
}

static struct output *find_main(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (is_panel(o->wlr_output) && o->wlr_output->enabled)
			return o;
	}
	wl_list_for_each(o, &s->outputs, link) {
		if (o->wlr_output->enabled)
			return o;
	}
	return NULL;
}

static struct output *find_second(struct server *s) {
	struct output *m = find_main(s), *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (o != m && o->wlr_output->enabled)
			return o;
	}
	return NULL;
}

struct wlr_output *outputs_panel(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (is_panel(o->wlr_output))
			return o->wlr_output;
	}
	return NULL;
}

int outputs_external(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		if (!is_panel(o->wlr_output) && o->wlr_output->enabled)
			return 1;
	}
	return 0;
}

struct wlr_output *outputs_main(struct server *s) {
	struct output *o = find_main(s);
	return o ? o->wlr_output : NULL;
}

struct wlr_output *outputs_second(struct server *s) {
	struct output *o = find_second(s);
	return o ? o->wlr_output : NULL;
}

static void paint_background(struct server *s, struct output *o) {
	if (o->bg_w < 1 || o->bg_h < 1)
		return;
	struct pixbuf *b = pixbuf_spare(o->bg, &o->bg_on, 1, o->bg_h);
	if (!b)
		return;
	for (int y = 0; y < o->bg_h; y++)
		b->px[(size_t)y * (b->stride / 4)] =
		    colors_background_at(&s->colors, s->entry, y, o->bg_h);
	wlr_scene_buffer_set_buffer(o->background, &b->base);
	wlr_scene_buffer_set_dest_size(o->background, o->bg_w, o->bg_h);
}

static void put(struct server *s, struct output *o, int x, int y, int screen) {
	struct wlr_output_layout_output *lo =
	    wlr_output_layout_add(s->output_layout, o->wlr_output, x, y);
	if (!o->in_layout && lo) {
		struct wlr_scene_output *so =
		    wlr_scene_output_create(s->scene, o->wlr_output);
		if (so) {
			wlr_scene_output_layout_add_output(s->scene_layout, lo, so);
			o->in_layout = 1;
		}
	}
	int w, h;
	wlr_output_effective_resolution(o->wlr_output, &w, &h);
	wlr_scene_node_set_position(&o->background->node, x, y);
	if (w != o->bg_w || h != o->bg_h) {
		o->bg_w = w;
		o->bg_h = h;
		paint_background(s, o);
	}
	wlr_scene_node_set_enabled(&o->background->node, true);
	header_place(o->header, x, y, w, h, screen);
	header_show(o->header, 1);
}

void outputs_apply(struct server *s) {
	struct output *m = find_main(s), *sec = find_second(s), *o;
	enum grid_screens mode = !sec        ? GRID_ONE
	                         : s->mirror ? GRID_MIRROR
	                                     : GRID_EXTENDED;
	grid_set_screens(&s->desk.grid, mode);

	wl_list_for_each(o, &s->outputs, link) {
		if (o != m && o != sec) {
			wlr_output_layout_remove(s->output_layout, o->wlr_output);
			wlr_scene_node_set_enabled(&o->background->node, false);
			header_show(o->header, 0);
		}
	}
	int mw = 0, mh = 0, sw = 0, sh = 0;
	if (m)
		wlr_output_effective_resolution(m->wlr_output, &mw, &mh);
	if (sec)
		wlr_output_effective_resolution(sec->wlr_output, &sw, &sh);
	if (m && sec && mode == GRID_EXTENDED && !s->screens.second_right) {
		put(s, sec, 0, 0, GRID_SECOND);
		put(s, m, sw, 0, GRID_MAIN);
	} else if (m && sec && mode == GRID_EXTENDED) {
		put(s, m, 0, 0, GRID_MAIN);
		put(s, sec, mw, 0, GRID_SECOND);
	} else {
		if (m)
			put(s, m, 0, 0, GRID_MAIN);
		if (sec)
			put(s, sec, 0, 0, GRID_SECOND);
	}
	if (sec && mode == GRID_MIRROR)
		header_show(sec->header, 0);
	int hm = m ? header_height(m->header) : 0;
	int hs = sec ? header_height(sec->header) : 0;
	if (mw - XDG_GAP <= 0 || mh - hm - XDG_GAP <= 0)
		return;
	desk_resize(&s->desk, mw - XDG_GAP, mh - hm - XDG_GAP);
	desk_resize_second(&s->desk, sw - XDG_GAP, sh - hs - XDG_GAP);
	server_arrange_all(s);
}

static struct output *canvas_output(struct server *s, int index) {
	if (s->desk.grid.screens == GRID_EXTENDED && desk_pos(index).h % 2)
		return find_second(s);
	return find_main(s);
}

void outputs_canvas_box(struct server *s, int index, struct wlr_box *box) {
	struct output *o = canvas_output(s, index);
	memset(box, 0, sizeof(*box));
	if (o)
		wlr_output_layout_get_box(s->output_layout, o->wlr_output, box);
}

int outputs_canvas_top(struct server *s, int index) {
	struct output *o = canvas_output(s, index);
	return o ? header_height(o->header) : 0;
}

void outputs_recolor(struct server *s) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) paint_background(s, o);
}

struct header *outputs_header(struct server *s, struct wlr_output *wo) {
	struct output *o;
	wl_list_for_each(o, &s->outputs,
	                 link) if (o->wlr_output == wo) return o->header;
	return NULL;
}

int outputs_screen_at(struct server *s, double x, double y) {
	struct wlr_output *o = wlr_output_layout_output_at(s->output_layout, x, y);
	if (!o)
		return -1;
	return o == outputs_second(s) && s->desk.grid.screens == GRID_EXTENDED
	           ? GRID_SECOND
	           : GRID_MAIN;
}

static void output_frame(struct wl_listener *listener, void *data) {
	(void)data;
	struct output *o = wl_container_of(listener, o, frame);
	struct wlr_scene_output *so =
	    wlr_scene_get_scene_output(o->server->scene, o->wlr_output);
	if (!so)
		return;
	wlr_scene_output_commit(so, NULL);
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	wlr_scene_output_send_frame_done(so, &now);
}

static void output_request_state(struct wl_listener *listener, void *data) {
	struct output *o = wl_container_of(listener, o, request_state);
	const struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(o->wlr_output, event->state);
	outputs_apply(o->server);
}

static void output_destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct output *o = wl_container_of(listener, o, destroy);
	struct server *s = o->server;
	flare_output_gone(s, o->wlr_output);
	wl_list_remove(&o->frame.link);
	wl_list_remove(&o->request_state.link);
	wl_list_remove(&o->destroy.link);
	wl_list_remove(&o->link);
	if (!s->stopping)
		wlr_scene_node_destroy(&o->background->node);
	pixbuf_drop(o->bg[0]);
	pixbuf_drop(o->bg[1]);
	header_destroy(o->header, s->stopping);
	free(o);
	if (!s->stopping) {
		outputs_apply(s);
		lock_cover(s);
	}
}

static void new_output(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_output);
	struct wlr_output *wlr_output = data;

	if (!wlr_output_init_render(wlr_output, s->allocator, s->renderer)) {
		fprintf(stderr, "%s: cannot render to it\n", wlr_output->name);
		return;
	}
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
	if (mode)
		wlr_output_state_set_mode(&state, mode);
	int ok = wlr_output_commit_state(wlr_output, &state);
	wlr_output_state_finish(&state);
	if (!ok) {
		fprintf(stderr, "%s: cannot enable it\n", wlr_output->name);
		return;
	}

	struct output *o = calloc(1, sizeof(*o));
	if (!o) {
		perror("calloc error");
		return;
	}
	o->background = wlr_scene_buffer_create(s->backgrounds, NULL);
	if (!o->background) {
		free(o);
		return;
	}
	wlr_scene_node_set_enabled(&o->background->node, false);
	wlr_scene_buffer_set_filter_mode(o->background, WLR_SCALE_FILTER_NEAREST);
	o->bg_on = -1;
	if (!s->entry && !s->intro_at) {
		s->intro_at = views_now();
		lock_curtain(s, 1, s->intro_at);
	}
	o->header = s->entry ? NULL : header_create(s);
	o->server = s;
	o->wlr_output = wlr_output;
	o->frame.notify = output_frame;
	wl_signal_add(&wlr_output->events.frame, &o->frame);
	o->request_state.notify = output_request_state;
	wl_signal_add(&wlr_output->events.request_state, &o->request_state);
	o->destroy.notify = output_destroy;
	wl_signal_add(&wlr_output->events.destroy, &o->destroy);
	wl_list_insert(s->outputs.prev, &o->link);
	outputs_apply(s);
	lock_cover(s);
}

void outputs_init(struct server *s) {
	s->new_output.notify = new_output;
	wl_signal_add(&s->backend->events.new_output, &s->new_output);
}

void outputs_finish(struct server *s) { wl_list_remove(&s->new_output.link); }

uint32_t outputs_background_at(struct server *s, struct wlr_output *wo, int y) {
	struct output *o;
	wl_list_for_each(o, &s->outputs, link) {
		const struct pixbuf *b = o->bg_on >= 0 ? o->bg[o->bg_on] : NULL;
		if (o->wlr_output == wo && b && y >= 0 && y < o->bg_h)
			return b->px[(size_t)y * (b->stride / 4)];
	}
	return 0;
}
