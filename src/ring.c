#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <time.h>
#include <tundra/draw.h>
#include <unistd.h>
#include <wlr/types/wlr_scene.h>

#include "anim.h"
#include "cursor.h"
#include "outputs.h"
#include "pixbuf.h"
#include "ring.h"
#include "round.h"
#include "server.h"
#include "wheel.h"
#include "xdg.h"

#define RING_PARTS 8
#define RING_FOCUS_MS 105
#define RING_SPEED_MS 400
#define RING_SMOOTH_MS 16
#define RING_FILE_MAX 4096

struct part {
	struct wlr_scene_buffer *node;
	struct pixbuf *buf[2];
	int on, x, y, w, h, corner;
	uint16_t *angle;
	uint8_t *n_out, *n_in;
};

struct ring {
	struct wl_list link;
	struct part part[RING_PARTS];
	int ow, oh, radius, x, y, cx, cy, shown, focused, clear, dark;
	struct anim intensity;
};

static uint64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}

struct ring *ring_new(struct server *s, struct wlr_scene_tree *tree) {
	struct ring *r = calloc(1, sizeof(*r));
	if (!r)
		return NULL;
	for (int i = 0; i < RING_PARTS; i++) {
		r->part[i].node = wlr_scene_buffer_create(tree, NULL);
		if (!r->part[i].node) {
			free(r);
			return NULL;
		}
		wlr_scene_node_set_enabled(&r->part[i].node->node, false);
	}
	anim_set(&r->intensity, 0);
	wl_list_insert(s->rings.prev, &r->link);
	return r;
}

static void drop_part(struct part *p) {
	free(p->angle);
	free(p->n_out);
	free(p->n_in);
	p->angle = NULL;
	p->n_out = p->n_in = NULL;
}

void ring_free(struct ring *r) {
	if (!r)
		return;
	for (int i = 0; i < RING_PARTS; i++) {
		drop_part(&r->part[i]);
		pixbuf_drop(r->part[i].buf[0]);
		pixbuf_drop(r->part[i].buf[1]);
	}
	wl_list_remove(&r->link);
	free(r);
}

void ring_hide(struct ring *r) {
	if (!r)
		return;
	r->shown = 0;
	for (int i = 0; i < RING_PARTS; i++)
		wlr_scene_node_set_enabled(&r->part[i].node->node, false);
}

static void layout(struct ring *r) {
	int R = r->radius, b = XDG_BORDER, ow = r->ow, oh = r->oh;
	int boxes[RING_PARTS][4] = {
	    {0, 0, R, R},          {ow - R, 0, R, R},
	    {0, oh - R, R, R},     {ow - R, oh - R, R, R},
	    {R, 0, ow - 2 * R, b}, {R, oh - b, ow - 2 * R, b},
	    {0, R, b, oh - 2 * R}, {ow - b, R, b, oh - 2 * R},
	};
	for (int i = 0; i < RING_PARTS; i++) {
		struct part *p = &r->part[i];
		drop_part(p);
		p->x = boxes[i][0];
		p->y = boxes[i][1];
		p->w = boxes[i][2] > 0 ? boxes[i][2] : 0;
		p->h = boxes[i][3] > 0 ? boxes[i][3] : 0;
		p->corner = i < 4;
		size_t n = (size_t)p->w * (size_t)p->h;
		if (!n)
			continue;
		p->angle = malloc(n * sizeof(*p->angle));
		if (p->corner) {
			p->n_out = malloc(n);
			p->n_in = malloc(n);
		}
		if (!p->angle || (p->corner && (!p->n_out || !p->n_in))) {
			drop_part(p);
			p->w = p->h = 0;
			continue;
		}
		if (p->corner)
			round_coverage(R, XDG_BORDER, (enum round_corner)i, p->n_out,
			               p->n_in);
		for (int y = 0; y < p->h; y++)
			for (int x = 0; x < p->w; x++)
				p->angle[y * p->w + x] =
				    (uint16_t)wheel_angle(r->x + p->x + x + 0.5 - r->cx,
				                          r->y + p->y + y + 0.5 - r->cy);
	}
}

static void paint(struct server *s, struct ring *r, uint64_t now) {
	int pct = (int)lround(anim_value(&r->intensity, now));
	int rot = (int)s->wheel_rot, sh = 2 * r->cy;
	for (int i = 0; i < RING_PARTS; i++) {
		struct part *p = &r->part[i];
		int show = r->shown && !r->dark && p->w > 0 && p->h > 0 && p->angle;
		wlr_scene_node_set_enabled(&p->node->node, show);
		if (!show)
			continue;
		struct pixbuf *b = pixbuf_spare(p->buf, &p->on, p->w, p->h);
		if (!b)
			continue;
		for (int y = 0; y < p->h; y++) {
			uint32_t *row = (uint32_t *)((char *)b->px + (size_t)y * b->stride);
			uint32_t bg =
			    colors_background_at(&s->colors, s->entry, r->y + p->y + y, sh);
			for (int x = 0; x < p->w; x++) {
				int k = y * p->w + x;
				uint32_t line = wheel_mix(
				    bg, s->wheel_lut[(p->angle[k] + rot) & (WHEEL_LUT - 1)],
				    pct);
				row[x] = p->corner ? round_mix(r->clear ? 0 : bg, line,
				                               p->n_out[k], p->n_in[k])
				                   : line;
			}
		}
		wlr_scene_buffer_set_buffer(p->node, &b->base);
		wlr_scene_node_set_position(&p->node->node, p->x, p->y);
	}
}

static int paint_all(struct server *s, uint64_t now) {
	struct ring *r;
	int busy = 0;
	wl_list_for_each(r, &s->rings, link) {
		if (!r->shown)
			continue;
		paint(s, r, now);
		busy |= anim_running(&r->intensity, now);
	}
	return busy;
}

static void schedule(struct server *s, int ms) {
	if (s->wheel_timer)
		wl_event_source_timer_update(s->wheel_timer, ms);
}

static int tick(void *data) {
	struct server *s = data;
	uint64_t now = now_ms();
	uint64_t dt = s->wheel_at ? now - s->wheel_at : 0;
	s->wheel_at = now;
	int turning = wheel_turning(&s->wheel, s->locked, s->status.power.battery,
	                            s->status.power.charging, now - s->last_input);
	anim_to(&s->wheel_speed, turning ? 1 : 0, now, RING_SPEED_MS);
	double v = anim_value(&s->wheel_speed, now);
	s->wheel_rot = fmod(s->wheel_rot + v * (double)dt * WHEEL_LUT /
	                                       (s->wheel.turn * 1000.0),
	                    WHEEL_LUT);
	int focus = paint_all(s, now);
	int turn = v > 0 || anim_running(&s->wheel_speed, now);
	if (focus)
		schedule(s, RING_SMOOTH_MS);
	else if (turn)
		schedule(s, 1000 / s->wheel.fps);
	else
		s->wheel_at = 0;
	return 0;
}

static void kick(struct server *s) {
	if (!s->wheel_at) {
		s->wheel_at = now_ms();
		schedule(s, 1);
	}
}

void rings_input(struct server *s) {
	s->last_input = now_ms();
	if (s->wheel.animate == WHEEL_ACTIVE)
		kick(s);
}

void rings_theme(struct server *s) {
	uint32_t stops[WHEEL_COLORS];
	struct ring *r;
	uint64_t now = now_ms();
	wl_list_for_each(r, &s->rings, link) {
		if (r->shown)
			anim_to(&r->intensity,
			        r->focused ? s->wheel.focused : s->wheel.unfocused, now,
			        RING_FOCUS_MS);
	}
	for (int i = 0; i < s->wheel.ncolors; i++)
		stops[i] = colors_named(s->theme, s->wheel.colors[i], s->colors.focus);
	wheel_lut(stops, s->wheel.ncolors, s->wheel_lut);
	paint_all(s, now_ms());
	kick(s);
}

static void config_path(char *path, size_t n, const char *name) {
	const char *base = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	if (base && *base)
		snprintf(path, n, "%s/tundra/borealis%s%s", base, *name ? "/" : "",
		         name);
	else
		snprintf(path, n, "%s/.config/tundra/borealis%s%s", home ? home : "",
		         *name ? "/" : "", name);
}

static void load(struct server *s) {
	char path[4096], text[RING_FILE_MAX + 1], err[WHEEL_ERR_MAX];
	config_path(path, sizeof(path), "borders");
	wheel_default(&s->wheel);
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	ssize_t n = read(fd, text, RING_FILE_MAX + 1);
	close(fd);
	if (n < 0 || n > RING_FILE_MAX) {
		fprintf(stderr, "borders: cannot read it, the defaults instead\n");
		return;
	}
	if (wheel_parse(text, (size_t)n, &s->wheel, err) < 0)
		fprintf(stderr, "borders: %s, the defaults instead\n", err);
}

static int arm(struct server *s) {
	char dir[4096];
	config_path(dir, sizeof(dir), "");
	if (s->wheel_wd >= 0)
		inotify_rm_watch(s->wheel_inotify, s->wheel_wd);
	for (s->wheel_level = 0; s->wheel_level < 16; s->wheel_level++) {
		s->wheel_wd = inotify_add_watch(
		    s->wheel_inotify, dir,
		    s->wheel_level ? IN_CREATE | IN_MOVED_TO
		                   : IN_CLOSE_WRITE | IN_MOVED_TO | IN_DELETE);
		if (s->wheel_wd >= 0)
			return 0;
		char *slash = strrchr(dir, '/');
		if (!slash || slash == dir)
			break;
		*slash = '\0';
	}
	s->wheel_wd = -1;
	return -1;
}

static int on_watch(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	char buf[4096];
	(void)mask;
	int mine = 0, deeper = 0;
	ssize_t n;
	while ((n = read(fd, buf, sizeof(buf))) > 0) {
		for (char *p = buf; p < buf + n;) {
			struct inotify_event *e = (struct inotify_event *)p;
			if (s->wheel_level && e->len)
				deeper = 1;
			else if (e->len && !strcmp(e->name, "borders"))
				mine |= 1;
			else if (e->len && !strcmp(e->name, "cursor"))
				mine |= 2;
			p += sizeof(*e) + e->len;
		}
	}
	if (deeper) {
		int was = s->wheel_level;
		arm(s);
		if (s->wheel_level < was)
			mine = 3;
	}
	if (mine & 1) {
		load(s);
		rings_theme(s);
	}
	if (mine & 2)
		cursor_reload(s);
	return 0;
}

int rings_init(struct server *s) {
	struct wl_event_loop *loop = wl_display_get_event_loop(s->display);
	load(s);
	anim_set(&s->wheel_speed, 0);
	s->wheel_timer = wl_event_loop_add_timer(loop, tick, s);
	if (!s->wheel_timer) {
		fprintf(stderr, "cannot time the borders\n");
		return -1;
	}
	s->wheel_wd = -1;
	s->wheel_inotify = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	if (s->wheel_inotify >= 0 && arm(s) == 0)
		s->wheel_watch = wl_event_loop_add_fd(loop, s->wheel_inotify,
		                                      WL_EVENT_READABLE, on_watch, s);
	rings_theme(s);
	return 0;
}

void rings_finish(struct server *s) {
	if (s->wheel_watch)
		wl_event_source_remove(s->wheel_watch);
	if (s->wheel_inotify >= 0)
		close(s->wheel_inotify);
	if (s->wheel_timer)
		wl_event_source_remove(s->wheel_timer);
	s->wheel_watch = s->wheel_timer = NULL;
	s->wheel_inotify = -1;
}

void ring_place(struct server *s, struct ring *r, int focused, int x, int y,
                int ow, int oh, int radius, int index) {
	struct wlr_box box;
	outputs_canvas_box(s, index, &box);
	ring_put(s, r, focused, x, y, ow, oh, radius, box.width / 2,
	         box.height / 2);
}

void ring_put(struct server *s, struct ring *r, int focused, int x, int y,
              int ow, int oh, int radius, int cx, int cy) {
	if (!r)
		return;
	uint64_t now = now_ms();
	if (ow < 2 * radius || oh < 2 * radius)
		radius = 0;
	int moved = !r->shown || r->ow != ow || r->oh != oh || r->x != x ||
	            r->y != y || r->radius != radius || r->cx != cx || r->cy != cy;
	r->ow = ow;
	r->oh = oh;
	r->x = x;
	r->y = y;
	r->radius = radius;
	r->cx = cx;
	r->cy = cy;
	if (moved)
		layout(r);
	int pct = focused ? s->wheel.focused : s->wheel.unfocused;
	if (!r->shown)
		anim_set(&r->intensity, pct);
	else
		anim_to(&r->intensity, pct, now, RING_FOCUS_MS);
	r->shown = 1;
	r->focused = focused;
	paint(s, r, now);
	if (anim_running(&r->intensity, now)) {
		s->wheel_at = 0;
		kick(s);
	}
}

void ring_clear(struct ring *r, int clear) {
	if (r)
		r->clear = clear;
}

void ring_dark(struct server *s, struct ring *r, int dark) {
	if (!r || r->dark == dark)
		return;
	r->dark = dark;
	paint(s, r, now_ms());
}

void ring_opacity(struct ring *r, float a) {
	for (int i = 0; r && i < RING_PARTS; i++)
		wlr_scene_buffer_set_opacity(r->part[i].node, a);
}

int ring_shown(const struct ring *r) { return r && r->shown; }

int ring_is_dark(const struct ring *r) { return r && r->dark; }

int ring_intensity(const struct ring *r, uint64_t now) {
	return r ? (int)lround(anim_value(&r->intensity, now)) : 0;
}

uint32_t ring_pixel(const struct ring *r, int part, int x, int y) {
	const struct part *p = &r->part[part];
	const struct pixbuf *b = p->buf[p->on >= 0 ? p->on : 0];
	if (!b || x >= p->w || y >= p->h)
		return 0;
	return *(const uint32_t *)((const char *)b->px + (size_t)y * b->stride +
	                           (size_t)x * 4);
}

void ring_part_box(const struct ring *r, int part, int *x, int *y, int *w,
                   int *h) {
	*x = r->part[part].x;
	*y = r->part[part].y;
	*w = r->part[part].w;
	*h = r->part[part].h;
}
