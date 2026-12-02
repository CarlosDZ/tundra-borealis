#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/timerfd.h>
#include <time.h>
#include <tundra/draw.h>
#include <unistd.h>
#include <wlr/types/wlr_scene.h>

#include "cursor.h"
#include "fill.h"
#include "header.h"
#include "lock.h"
#include "outputs.h"
#include "pixbuf.h"
#include "ring.h"
#include "server.h"
#include "views.h"
#include "wheel.h"

struct header {
	struct wl_list link;
	struct server *server;
	struct wlr_scene_tree *tree;
	struct wlr_scene_buffer *node;
	struct ring *ring;
	struct pixbuf *buf[2];
	int on;
	struct tdraw_font *font;
	const char *use;
	int x, y, w, screen_h, line, ow, oh, screen, shown, ink_top, ink_h;
	int stale;
	char place[HEAD_TEXT], clock[HEAD_TEXT];
	uint32_t surface, accent, text, dim, focus;
	unsigned int cells, drawn;
	struct head_layout l;
	int n;
	struct anim away;
};

struct ind {
	struct tdraw_art *art;
	int value, scale, w, h, num;
};

static const struct glyphs *pixel_font(const struct header *h) {
	const struct glyphs *g = &h->server->status.glyphs;
	return g->mask ? g : NULL;
}

static int text_k(const struct header *h) {
	const struct glyphs *g = pixel_font(h);
	return g ? head_fit(h->line, g->h) : 1;
}

static int text_w(struct header *h, const char *t, size_t n) {
	const struct glyphs *g = pixel_font(h);
	if (g)
		return glyphs_width(g, n, text_k(h));
	int w = h->font ? tdraw_text_width(h->font, t, n) : 0;
	return w > 0 ? w : 0;
}

static void text(struct header *h, struct tdraw_canvas *c, int x, int y,
                 const char *t, size_t n, uint32_t color) {
	const struct glyphs *g = pixel_font(h);
	if (g)
		glyphs_draw(g, c, x, y, text_k(h), t, n, color);
	else if (h->font)
		tdraw_text(c, h->font, x, y, t, n, color);
}

static int indicators(struct header *h, struct ind *ind) {
	const struct status *st = &h->server->status;
	struct tdraw_art *art[HEAD_IND] = {st->battery.art, st->brightness.art};
	int value[HEAD_IND] = {st->power.battery, st->power.brightness}, n = 0;
	for (int i = 0; i < HEAD_IND; i++) {
		if (value[i] < 0)
			continue;
		struct ind *d = &ind[n++];
		d->art = art[i];
		d->value = value[i];
		d->num = i;
		d->w = d->h = 0;
		if (d->art)
			tdraw_art_size(d->art, &d->w, &d->h);
		d->scale = head_fit(h->line, d->h);
	}
	return n;
}

static unsigned int occupied(const struct server *s, int index) {
	if (s->desk.canvas[index].n > 0 || s->desk.fullscreen[index])
		return 1;
	for (int k = 0; k < FIXED_MAX; k++)
		if (s->desk.pinned[index][k])
			return 1;
	return 0;
}

static unsigned int cells_of(const struct server *s, struct grid_pos shown) {
	unsigned int bits = 0;
	for (int i = 0; i < HEAD_CELLS; i++)
		bits |= occupied(s, desk_index((struct grid_pos){i + 1, shown.d})) << i;
	return bits;
}

static void paint_cells(struct header *h, struct tdraw_canvas *c,
                        struct grid_pos shown, unsigned int bits) {
	struct tdraw_art *a = h->server->status.cells.art;
	const struct head_layout *l = &h->l;
	int k = l->cell_k;
	for (int i = 0; a && i < HEAD_CELLS; i++) {
		const char *state = i + 1 == shown.h ? "current"
		                    : bits >> i & 1  ? "used"
		                                     : "empty";
		if (tdraw_art_play(a, state, 0) < 0)
			continue;
		tdraw_art_advance(a, 0, NULL);
		tdraw_art(c, a, l->cell_x + i * (l->cell + l->cell_gap), l->cell_y, k,
		          0);
	}
}

static void paint_nums(struct header *h, struct tdraw_canvas *c,
                       const struct ind *ind, int n, uint64_t now) {
	const struct status *st = &h->server->status;
	tdraw_clip(c, HEAD_BORDER, HEAD_BORDER, h->ow - 2 * HEAD_BORDER,
	           h->oh - 2 * HEAD_BORDER);
	for (int i = 0; i < n; i++) {
		const struct head_num *m = &st->num[ind[i].num];
		double at = head_num_at(m, now);
		char t[16];
		if (at <= 0)
			continue;
		int y = h->l.y - (int)((1 - at) * (h->l.y + h->line) + 0.5);
		snprintf(t, sizeof(t), "%d %%", m->value);
		text(h, c, h->l.num_x[i] + h->l.num_w - text_w(h, t, strlen(t)), y, t,
		     strlen(t), h->server->colors.text);
	}
	tdraw_unclip(c);
}

static void paint_lid(struct header *h, struct tdraw_canvas *c, int left,
                      int right) {
	struct tdraw_art *a = h->server->status.lid.art;
	int aw = 0, ah = 0, scale, x;
	if (!a)
		return;
	tdraw_art_size(a, &aw, &ah);
	scale = head_fit(h->line, ah);
	x = head_between(left, right, aw * scale);
	if (x >= 0)
		tdraw_art(c, a, x, (h->oh - ah * scale) / 2, scale, 0);
}

static void paint(struct header *h, const char *place, struct grid_pos shown,
                  unsigned int bits) {
	struct server *s = h->server;
	const struct colors *c = &s->colors;
	struct pixbuf *b = pixbuf_spare(h->buf, &h->on, h->ow, h->oh);
	if (!b)
		return;
	uint64_t now = status_now();
	struct ind ind[HEAD_IND];
	int n = indicators(h, ind);
	size_t pl = strlen(place), dl = head_date_len(s->clock);
	const char *time = head_time(s->clock);
	const struct glyphs *g = pixel_font(h);
	int cw = 0, ch = 0;
	if (s->status.cells.art)
		tdraw_art_size(s->status.cells.art, &cw, &ch);
	int ck = head_fit(h->line, ch);
	struct head_widths in = {
	    .ink_top = g ? 0 : h->ink_top,
	    .ink_h = g ? g->h * text_k(h) : h->ink_h,
	    .cell = ch * ck,
	    .cell_gap = 2 * ck,
	    .cell_after = 2 * ck,
	    .place = text_w(h, place, pl),
	    .date = text_w(h, s->clock, dl),
	    .gap = dl ? text_w(h, "  ", 2) : 0,
	    .time = text_w(h, time, strlen(time)),
	    .num = text_w(h, "100 %", 5),
	    .net = h->line,
	    .n = n,
	};
	for (int i = 0; i < n; i++)
		in.icon[i] = ind[i].art ? ind[i].w * ind[i].scale : h->line;
	head_layout(h->ow, h->line, &in, &h->l);
	h->l.cell_k = ck;
	tdraw_fill(b->canvas, 0, 0, h->ow, h->oh, c->surface);
	text(h, b->canvas, h->l.place_x, h->l.y, place, pl, c->accent);
	text(h, b->canvas, h->l.date_x, h->l.y, s->clock, dl, c->dim);
	text(h, b->canvas, h->l.time_x, h->l.y, time, strlen(time), c->text);
	paint_cells(h, b->canvas, shown, bits);
	for (int i = 0; i < n; i++)
		if (ind[i].art)
			tdraw_art(b->canvas, ind[i].art, h->l.icon_x[i],
			          (h->oh - ind[i].h * ind[i].scale) / 2, ind[i].scale, 0);
	paint_nums(h, b->canvas, ind, n, now);
	paint_lid(h, b->canvas, h->l.clock_end, h->l.net_x);
	wlr_scene_buffer_set_buffer(h->node, &b->base);
	ring_put(s, h->ring, 0, HEAD_SIDE, HEAD_TOP, h->ow, h->oh, HEAD_RADIUS,
	         h->w / 2, h->screen_h / 2);
	snprintf(h->place, sizeof(h->place), "%s", place);
	snprintf(h->clock, sizeof(h->clock), "%s", s->clock);
	h->surface = c->surface;
	h->accent = c->accent;
	h->text = c->text;
	h->dim = c->dim;
	h->focus = c->place;
	h->cells = bits | (unsigned int)shown.h << HEAD_CELLS;
	h->drawn = s->status.drawn;
	h->n = n;
	h->stale = 0;
}

void header_refresh(struct server *s) {
	struct header *h;
	uint64_t now = views_now();
	wl_list_for_each(h, &s->headers, link) {
		char place[HEAD_TEXT];
		if (!h->shown || h->ow < 1)
			continue;
		struct grid_pos shown = grid_shown(&s->desk.grid, h->screen);
		int full = s->desk.fullscreen[desk_index(shown)] != 0;
		anim_to(&h->away, full, now, MOTION_MOVE_MS * s->motion.scale);
		if (anim_running(&h->away, now))
			views_kick(s);
		unsigned int bits = cells_of(s, shown);
		head_place(shown, place);
		if (h->stale || strcmp(place, h->place) || strcmp(s->clock, h->clock) ||
		    h->surface != s->colors.surface || h->accent != s->colors.accent ||
		    h->text != s->colors.text || h->dim != s->colors.dim ||
		    h->focus != s->colors.place ||
		    h->cells != (bits | (unsigned int)shown.h << HEAD_CELLS) ||
		    h->drawn != s->status.drawn)
			paint(h, place, shown, bits);
	}
}

struct header *header_create(struct server *s) {
	struct header *h = calloc(1, sizeof(*h));
	if (!h)
		return NULL;
	h->tree = wlr_scene_tree_create(s->header_tree);
	h->node = h->tree ? wlr_scene_buffer_create(h->tree, NULL) : NULL;
	h->ring = h->node ? ring_new(s, h->tree) : NULL;
	if (!h->ring) {
		if (h->tree)
			wlr_scene_node_destroy(&h->tree->node);
		free(h);
		return NULL;
	}
	h->server = s;
	h->on = -1;
	h->shown = 1;
	h->stale = 1;
	if (s->intro_at && views_now() < lock_intro_ms(s, 2)) {
		h->away.from = 1;
		h->away.to = 0;
		h->away.start = lock_intro_ms(s, 1);
		h->away.ms = MOTION_MOVE_MS * s->curtain_scale;
	}
	wl_list_insert(s->headers.prev, &h->link);
	return h;
}

void header_destroy(struct header *h, int scene_gone) {
	if (!h)
		return;
	wl_list_remove(&h->link);
	if (!scene_gone)
		wlr_scene_node_destroy(&h->tree->node);
	ring_free(h->ring);
	pixbuf_drop(h->buf[0]);
	pixbuf_drop(h->buf[1]);
	tdraw_font_free(h->font);
	free(h);
}

static void measure_ink(struct header *h) {
	static const char sample[] = "P0123456789";
	int w = h->font ? tdraw_text_width(h->font, sample, sizeof(sample) - 1) : 0;
	int ht = 3 * h->line;
	h->ink_top = h->ink_h = 0;
	if (w < 1)
		return;
	uint32_t *px = calloc((size_t)w * (size_t)ht, sizeof(*px));
	struct tdraw_canvas *c = px ? tdraw_canvas_new(px, w, ht, w * 4) : NULL;
	int top = -1, bottom = -1;
	if (c && tdraw_text(c, h->font, 0, h->line, sample, sizeof(sample) - 1,
	                    0xffffffffu) == 0) {
		for (int y = 0; y < ht; y++)
			for (int x = 0; x < w; x++)
				if (px[(size_t)y * (size_t)w + (size_t)x] >> 24 > 0x80) {
					if (top < 0)
						top = y;
					bottom = y;
					break;
				}
	}
	if (top >= 0) {
		h->ink_top = top - h->line;
		h->ink_h = bottom - top + 1;
	}
	tdraw_canvas_free(c);
	free(px);
}

static void set_line(struct header *h, int screen_h) {
	static const char *const uses[] = {"ui.bold", "ui"};
	const char *err = "no fonts";
	int target = head_target(screen_h), line = target;
	struct tdraw_font *font = NULL;
	const char *use = NULL;
	for (size_t u = 0; u < sizeof(uses) / sizeof(*uses) && !font; u++) {
		int exact = tdraw_font_exact(uses[u], target, &err);
		if (exact == -1)
			err = "out of memory";
		if (exact < 0)
			continue;
		line = exact ? exact : target;
		font = tdraw_font_open(uses[u], line, &err);
		use = uses[u];
	}
	if (!font) {
		fprintf(stderr, "header: %s\n", err);
		line = target;
		use = NULL;
	}
	tdraw_font_free(h->font);
	h->font = font;
	h->use = use;
	h->screen_h = screen_h;
	h->line = line;
	h->oh = head_outer(line);
	measure_ink(h);
}

static int put_tree(struct header *h, uint64_t now) {
	double v = anim_value(&h->away, now);
	wlr_scene_node_set_position(&h->tree->node, h->x + HEAD_SIDE,
	                            h->y + HEAD_TOP -
	                                (int)lround(v * (HEAD_TOP + h->oh)));
	wlr_scene_buffer_set_opacity(h->node, (float)(1 - v));
	ring_opacity(h->ring, (float)(1 - v));
	return anim_running(&h->away, now);
}

int headers_step(struct server *s, uint64_t now) {
	struct header *h;
	int busy = 0;
	wl_list_for_each(h, &s->headers, link) busy |= put_tree(h, now);
	return busy;
}

void header_place(struct header *h, int x, int y, int w, int screen_h,
                  int screen) {
	if (!h)
		return;
	if (screen_h != h->screen_h)
		set_line(h, screen_h);
	h->x = x;
	h->y = y;
	h->w = w;
	h->ow = w - 2 * HEAD_SIDE > 0 ? w - 2 * HEAD_SIDE : 0;
	h->screen = screen;
	h->stale = 1;
	put_tree(h, views_now());
}

void header_show(struct header *h, int shown) {
	if (!h)
		return;
	h->shown = shown;
	h->stale = 1;
	wlr_scene_node_set_enabled(&h->tree->node, shown);
	if (!shown)
		ring_hide(h->ring);
}

int header_line(const struct header *h) { return h ? h->line : 0; }

int header_height(const struct header *h) {
	return h ? head_space(h->line) : 0;
}

static void tick(struct server *s) {
	time_t now = time(NULL);
	struct tm tm;
	if (localtime_r(&now, &tm))
		head_clock(&tm, s->clock);
}

static void arm(struct server *s) {
	struct itimerspec at = {0};
	at.it_value.tv_sec = head_next_minute(time(NULL));
	if (timerfd_settime(s->minute_fd,
	                    TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &at,
	                    NULL) < 0)
		perror("timerfd_settime error");
}

static int on_minute(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	uint64_t n;
	(void)mask;
	if (read(fd, &n, sizeof(n)) < 0)
		n = 0;
	tick(s);
	arm(s);
	status_update(s);
	return 0;
}

static int load_theme(struct server *s) {
	const char *err;
	int r = tdraw_theme_load(s->theme, &err);
	if (r == -1)
		fprintf(stderr, "theme: out of memory\n");
	else if (r == -2)
		fprintf(stderr, "theme: %s, the colors stay\n", err);
	if (r == 1)
		colors_load(&s->colors, s->theme);
	return r == 1;
}

static int on_theme(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	(void)fd;
	(void)mask;
	if (load_theme(s)) {
		status_theme(s);
		fill_theme(s);
		rings_theme(s);
		cursor_reload(s);
		outputs_recolor(s);
		server_arrange_all(s);
	}
	return 0;
}

int header_init(struct server *s) {
	struct wl_event_loop *loop = wl_display_get_event_loop(s->display);
	colors_load(&s->colors, NULL);
	tick(s);
	s->theme = tdraw_theme_open();
	if (s->theme) {
		load_theme(s);
		int fd = tdraw_theme_fd(s->theme);
		if (fd >= 0)
			s->theme_source =
			    wl_event_loop_add_fd(loop, fd, WL_EVENT_READABLE, on_theme, s);
		if (!s->theme_source)
			fprintf(stderr, "theme: not watched, changes need a restart\n");
	}
	s->minute_fd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);
	if (s->minute_fd < 0) {
		perror("timerfd_create error");
		return -1;
	}
	s->minute_source = wl_event_loop_add_fd(loop, s->minute_fd,
	                                        WL_EVENT_READABLE, on_minute, s);
	if (!s->minute_source) {
		fprintf(stderr, "cannot watch the clock\n");
		return -1;
	}
	arm(s);
	return 0;
}

void header_finish(struct server *s) {
	if (s->theme_source)
		wl_event_source_remove(s->theme_source);
	if (s->minute_source)
		wl_event_source_remove(s->minute_source);
	if (s->minute_fd >= 0)
		close(s->minute_fd);
	tdraw_theme_free(s->theme);
	s->theme_source = s->minute_source = NULL;
	s->minute_fd = -1;
	s->theme = NULL;
}

#ifdef TUNDRA_BOREALIS_TEST
void header_info(const struct header *h, struct header_info *i) {
	i->x = h->x + HEAD_SIDE;
	i->y = h->y + HEAD_TOP;
	i->w = h->ow;
	i->h = h->oh;
	i->line = h->line;
	i->shown = h->shown;
	i->font = pixel_font(h) ? "font" : h->font ? h->use : "-";
	i->place = h->place;
	i->clock = h->clock;
	i->cells = h->cells;
	i->n = h->n;
	for (int k = 0; k < h->n && k < HEAD_IND; k++) {
		i->icon_x[k] = h->l.icon_x[k];
		i->num_x[k] = h->l.num_x[k];
	}
	i->net_x = h->l.net_x;
	i->ring = h->ring;
	i->away = (int)(anim_value(&h->away, views_now()) * 100 + 0.5);
	i->tree_y = h->tree->node.y;
}

uint32_t header_pixel(const struct header *h, int x, int y) {
	const struct pixbuf *b = h && h->on >= 0 ? h->buf[h->on] : NULL;
	if (!b || x < 0 || y < 0 || x >= b->base.width || y >= b->base.height)
		return 0;
	return b->px[(size_t)y * (b->stride / 4) + (size_t)x];
}
#endif
