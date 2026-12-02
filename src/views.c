#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "header.h"
#include "lock.h"
#include "motion.h"
#include "outputs.h"
#include "server.h"
#include "veil.h"
#include "views.h"

#define VIEWS_GAIN 2.0

uint64_t views_now(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

static int key_of(const struct grid *g) {
	return desk_index(grid_shown(g, GRID_MAIN));
}

int views_set(struct server *s, int key, int out[2]) {
	out[0] = key;
	if (s->desk.grid.screens != GRID_EXTENDED)
		return 1;
	struct grid_pos p = desk_pos(key);
	p.h--;
	if (!grid_valid(p))
		return 1;
	out[1] = desk_index(p);
	return 2;
}

static void dir_of(enum grid_dir dir, int *sx, int *sy) {
	*sx = dir == GRID_RIGHT ? 1 : dir == GRID_LEFT ? -1 : 0;
	*sy = dir == GRID_DEEPER ? 1 : dir == GRID_SHALLOWER ? -1 : 0;
}

static void schedule(struct server *s, int ms) {
	if (s->motion_timer)
		wl_event_source_timer_update(s->motion_timer, ms);
}

static void place(struct server *s, int c, double ox, double oy, int lw,
                  int lh) {
	struct wlr_box box;
	outputs_canvas_box(s, c, &box);
	wlr_scene_node_set_position(&s->canvas[c]->node,
	                            box.x + (int)lround(ox * lw),
	                            box.y + (int)lround(oy * lh));
	wlr_scene_node_set_enabled(&s->canvas[c]->node, true);
}

static void put(struct server *s, uint64_t now) {
	struct motion_at a;
	struct wlr_box lb;
	int cur[2], out[2], nc, no = 0;
	wlr_output_layout_get_box(s->output_layout, NULL, &lb);
	motion_at(&s->motion, now, &a);
	nc = views_set(s, s->motion.cur, cur);
	if (a.out >= 0 && a.out != s->motion.cur)
		no = views_set(s, a.out, out);
	for (int c = 0; c < DESK_CANVASES; c++)
		wlr_scene_node_set_enabled(&s->canvas[c]->node, false);
	for (int i = 0; i < no; i++)
		place(s, out[i], a.ox, a.oy, lb.width, lb.height);
	for (int i = 0; i < nc; i++)
		place(s, cur[i], a.cx, a.cy, lb.width, lb.height);
	int busy = veils_step(s, now) | headers_step(s, now) | lock_step(s, now);
	if (motion_busy(&s->motion, now) || busy)
		schedule(s, MOTION_FRAME_MS);
}

void views_kick(struct server *s) { schedule(s, 1); }

static int tick(void *data) {
	put(data, views_now());
	return 0;
}

void views_apply(struct server *s) {
	uint64_t now = views_now();
	int key = key_of(&s->desk.grid);
	if (s->view_mode != (int)s->desk.grid.screens || s->motion.cur < 0) {
		s->view_mode = (int)s->desk.grid.screens;
		motion_init(&s->motion, key, s->motion.scale);
	} else if (key != s->motion.cur) {
		struct grid_pos a = desk_pos(s->motion.cur), b = desk_pos(key);
		motion_go(&s->motion, key, motion_sign(b.h - a.h),
		          motion_sign(b.d - a.d), now);
	}
	put(s, now);
}

int views_home(struct server *s) {
	struct wlr_box lb;
	int cur[2], n;
	if (!motion_busy(&s->motion, views_now()))
		return 0;
	wlr_output_layout_get_box(s->output_layout, NULL, &lb);
	for (int c = 0; c < DESK_CANVASES; c++)
		wlr_scene_node_set_enabled(&s->canvas[c]->node, false);
	n = views_set(s, s->motion.cur, cur);
	for (int i = 0; i < n; i++)
		place(s, cur[i], 0, 0, lb.width, lb.height);
	return 1;
}

void views_resume(struct server *s) { put(s, views_now()); }

void views_bounce(struct server *s, enum grid_dir dir) {
	int sx, sy;
	dir_of(dir, &sx, &sy);
	motion_bounce(&s->motion, sx, sy, views_now());
	put(s, views_now());
}

void views_drag(struct server *s, double dx, double dy) {
	struct wlr_box lb;
	enum grid_dir dir;
	int sx, sy, to = -1;
	double ax = fabs(dx), ay = fabs(dy);
	if (ax < 1 && ay < 1)
		return;
	if (ax >= ay)
		dir = dx > 0 ? GRID_RIGHT : GRID_LEFT;
	else
		dir = dy < 0 ? GRID_DEEPER : GRID_SHALLOWER;
	dir_of(dir, &sx, &sy);
	wlr_output_layout_get_box(s->output_layout, NULL, &lb);
	double unit = sx ? lb.width : lb.height;
	double f = unit > 0 ? (sx ? ax : ay) * VIEWS_GAIN / unit : 0;
	struct grid g = s->desk.grid;
	struct grid_pos p;
	if (grid_step(&g, dir, &p) == 0 && grid_goto(&g, p) == 0 &&
	    key_of(&g) != s->motion.cur)
		to = key_of(&g);
	motion_drag(&s->motion, to, sx, sy, f > 1 ? 1 : f);
	put(s, views_now());
}

void views_release(struct server *s) {
	motion_release(&s->motion, views_now());
	put(s, views_now());
}

int views_init(struct server *s) {
	struct wl_event_loop *loop = wl_display_get_event_loop(s->display);
	uint64_t scale = 1;
#ifdef TUNDRA_BOREALIS_TEST
	const char *slow = getenv("TUNDRA_BOREALIS_SLOW");
	if (slow && *slow)
		scale = strtoull(slow, NULL, 10);
#endif
	motion_init(&s->motion, -1, scale);
	s->view_mode = -1;
	s->motion_timer = wl_event_loop_add_timer(loop, tick, s);
	if (!s->motion_timer) {
		fprintf(stderr, "cannot time the motion\n");
		return -1;
	}
	return 0;
}

void views_finish(struct server *s) {
	veils_finish(s);
	if (s->motion_timer)
		wl_event_source_remove(s->motion_timer);
	s->motion_timer = NULL;
}
