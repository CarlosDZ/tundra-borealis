#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_xdg_shell.h>

#include "lock.h"
#include "motion.h"
#include "outputs.h"
#include "pixbuf.h"
#include "server.h"
#include "veil.h"
#include "views.h"
#include "xdg.h"

#define VEIL_DIV 8

struct veil {
	struct server *server;
	struct wlr_scene_buffer *node;
	struct pixbuf *buf[2];
	int on, ow, oh, y0, sh, closing;
	uint64_t start;
};

struct ghost {
	struct wl_list link;
	struct wlr_scene_tree *tree;
	struct veil *veil;
};

static bool no_input(struct wlr_scene_buffer *b, double *sx, double *sy) {
	(void)b;
	(void)sx;
	(void)sy;
	return false;
}

static double elapsed(const struct veil *v, uint64_t now) {
	if (now <= v->start)
		return 0;
	return (double)(now - v->start) / (double)v->server->motion.scale;
}

static int running(const struct veil *v, uint64_t now) {
	return elapsed(v, now) < MOTION_EDGE_MS;
}

static void paint(struct veil *v, uint64_t now) {
	struct server *s = v->server;
	int cols = v->ow / VEIL_DIV + 2, rows = v->oh / VEIL_DIV + 2;
	double t = elapsed(v, now);
	if (v->ow < 1 || v->oh < 1)
		return;
	struct pixbuf *b = pixbuf_spare(v->buf, &v->on, cols, rows);
	if (!b)
		return;
	for (int j = 0; j < rows; j++) {
		double py = (double)j * v->oh / (rows - 1);
		uint32_t bg =
		    colors_background_at(&s->colors, s->entry, v->y0 + (int)py, v->sh);
		uint32_t *row = b->px + (size_t)j * (b->stride / 4);
		for (int i = 0; i < cols; i++) {
			double px = (double)i * v->ow / (cols - 1);
			double a =
			    motion_veil(motion_dist(px, py, v->ow, v->oh), t, v->closing);
			uint32_t al = (uint32_t)lround(a * 255), c = al << 24;
			for (int sh = 0; sh <= 16; sh += 8)
				c |= ((bg >> sh & 0xff) * al + 127) / 255 << sh;
			row[i] = c;
		}
	}
	wlr_scene_buffer_set_buffer(v->node, &b->base);
	wlr_scene_buffer_set_dest_size(v->node, v->ow, v->oh);
}

struct veil *veil_new(struct server *s, struct wlr_scene_tree *parent, int ow,
                      int oh, int y0, int sh, int closing, uint64_t now) {
	struct veil *v = calloc(1, sizeof(*v));
	if (!v)
		return NULL;
	v->node = wlr_scene_buffer_create(parent, NULL);
	if (!v->node) {
		free(v);
		return NULL;
	}
	v->node->point_accepts_input = no_input;
	v->server = s;
	v->on = -1;
	v->closing = closing;
	v->start = now;
	veil_size(v, ow, oh, y0, sh);
	paint(v, now);
	return v;
}

void veil_size(struct veil *v, int ow, int oh, int y0, int sh) {
	v->ow = ow;
	v->oh = oh;
	v->y0 = y0;
	v->sh = sh;
	wlr_scene_node_raise_to_top(&v->node->node);
}

void veil_free(struct veil *v, int scene_gone) {
	if (!v)
		return;
	if (!scene_gone)
		wlr_scene_node_destroy(&v->node->node);
	pixbuf_drop(v->buf[0]);
	pixbuf_drop(v->buf[1]);
	free(v);
}

double veil_cover(const struct veil *v, uint64_t now) {
	if (!v)
		return 0;
	return motion_veil(0, elapsed(v, now), v->closing);
}

static int screen_of(struct server *s, struct window *w, int *x, int *y,
                     int *sh) {
	struct window *root = xdg_root(w);
	int c = desk_find(&s->desk, root->id), lx, ly;
	struct wlr_box box;
	if (c < 0 || !wlr_scene_node_coords(&w->tree->node, &lx, &ly))
		return -1;
	outputs_canvas_box(s, c, &box);
	*x = lx - s->canvas[c]->node.x;
	*y = ly - s->canvas[c]->node.y;
	*sh = box.height;
	return c;
}

void veils_open(struct server *s, struct window *w) {
	int x, y, sh;
	if (w->veil || screen_of(s, w, &x, &y, &sh) < 0)
		return;
	uint64_t now = views_now(), start = now;
	if (s->intro_at && start < lock_intro_ms(s, 2))
		start = lock_intro_ms(s, 2);
	w->veil = veil_new(s, w->tree, w->ow, w->oh, y, sh, 0, start);
	views_kick(s);
}

void veils_restart(struct server *s, struct window *w) {
	veil_free(w->veil, 0);
	w->veil = NULL;
	veils_open(s, w);
}

void veils_resize(struct server *s, struct window *w) {
	int x, y, sh;
	if (w->veil && screen_of(s, w, &x, &y, &sh) >= 0)
		veil_size(w->veil, w->ow, w->oh, y, sh);
}

static void copy(struct wlr_scene_tree *dst, struct wlr_scene_node *n, int x,
                 int y, const struct wlr_scene_node *skip) {
	if (n == skip)
		return;
	x += n->x;
	y += n->y;
	if (n->type == WLR_SCENE_NODE_TREE) {
		struct wlr_scene_tree *t = wlr_scene_tree_from_node(n);
		struct wlr_scene_node *c;
		wl_list_for_each(c, &t->children, link) copy(dst, c, x, y, skip);
	} else if (n->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_buffer *b = wlr_scene_buffer_from_node(n);
		if (!b->buffer)
			return;
		struct wlr_scene_buffer *g = wlr_scene_buffer_create(dst, b->buffer);
		if (!g)
			return;
		g->point_accepts_input = no_input;
		wlr_scene_node_set_position(&g->node, x, y);
		wlr_scene_buffer_set_source_box(g, &b->src_box);
		wlr_scene_buffer_set_dest_size(g, b->dst_width, b->dst_height);
		wlr_scene_buffer_set_transform(g, b->transform);
		wlr_scene_buffer_set_opacity(g, b->opacity);
		wlr_scene_buffer_set_filter_mode(g, b->filter_mode);
	}
}

void veils_close(struct server *s, struct window *w) {
	int x, y, sh, c = screen_of(s, w, &x, &y, &sh);
	if (c < 0 || !w->tree->node.enabled || s->stopping)
		return;
	struct ghost *g = calloc(1, sizeof(*g));
	if (!g)
		return;
	g->tree = wlr_scene_tree_create(s->canvas[c]);
	if (!g->tree) {
		free(g);
		return;
	}
	wlr_scene_node_set_position(&g->tree->node, x, y);
	struct wlr_scene_node *child;
	wl_list_for_each(child, &w->tree->children, link)
	    copy(g->tree, child, 0, 0, w->veil ? &w->veil->node->node : NULL);
	g->veil = veil_new(s, g->tree, w->ow, w->oh, y, sh, 1, views_now());
	wl_list_insert(&s->ghosts, &g->link);
	views_kick(s);
}

static void ghost_free(struct ghost *g, int scene_gone) {
	wl_list_remove(&g->link);
	veil_free(g->veil, 1);
	if (!scene_gone)
		wlr_scene_node_destroy(&g->tree->node);
	free(g);
}

int veils_step(struct server *s, uint64_t now) {
	struct window *w;
	struct ghost *g, *tmp;
	int busy = 0;
	wl_list_for_each(w, &s->windows, link) {
		if (w->veil) {
			if (running(w->veil, now)) {
				paint(w->veil, now);
				busy = 1;
			} else {
				veil_free(w->veil, 0);
				w->veil = NULL;
			}
		}
		if (anim_running(&w->mx, now) || anim_running(&w->my, now))
			busy = 1;
		if (w->moving) {
			wlr_scene_node_set_position(&w->tree->node,
			                            (int)lround(anim_value(&w->mx, now)),
			                            (int)lround(anim_value(&w->my, now)));
			w->moving = anim_running(&w->mx, now) || anim_running(&w->my, now);
		}
	}
	wl_list_for_each_safe(g, tmp, &s->ghosts, link) {
		if (running(g->veil, now)) {
			paint(g->veil, now);
			busy = 1;
		} else {
			ghost_free(g, 0);
		}
	}
	return busy;
}

int veils_ghosts(struct server *s) { return wl_list_length(&s->ghosts); }

void veils_finish(struct server *s) {
	struct ghost *g, *tmp;
	wl_list_for_each_safe(g, tmp, &s->ghosts, link) ghost_free(g, 0);
}
