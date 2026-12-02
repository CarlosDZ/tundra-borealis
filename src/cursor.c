#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <tundra/draw.h>
#include <unistd.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_seat.h>

#include "art.h"
#include "cursor.h"
#include "pixbuf.h"
#include "server.h"

#define CURSOR_FILE_MAX 16384
#define CURSOR_PNG_MAX (4 << 20)

static long slurp(const char *path, char *buf, size_t max) {
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -1;
	size_t n = 0;
	ssize_t r;
	while (n < max && (r = read(fd, buf + n, max - n)) > 0)
		n += (size_t)r;
	close(fd);
	return n >= max ? -2 : (long)n;
}

static void conf_path(char *path, size_t n) {
	const char *base = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
	if (base && *base)
		snprintf(path, n, "%s/tundra/borealis/cursor", base);
	else
		snprintf(path, n, "%s/.config/tundra/borealis/cursor",
		         home ? home : "");
}

static void load_conf(struct server *s) {
	static char text[CURSOR_FILE_MAX];
	char path[4096], err[POINTER_ERR_MAX];
	pointer_conf_default(&s->pconf);
	conf_path(path, sizeof(path));
	long n = slurp(path, text, sizeof(text));
	if (n == -2)
		fprintf(stderr, "cursor: too long, the defaults instead\n");
	if (n >= 0 && pointer_conf_parse(text, (size_t)n, &s->pconf, err) < 0)
		fprintf(stderr, "cursor: %s, the defaults instead\n", err);
}

static void load_shapes(struct server *s) {
	static char text[CURSOR_FILE_MAX];
	char dir[4096], path[4200], err[POINTER_ERR_MAX];
	long n = -1;
	art_user_dir(dir, sizeof(dir));
	if (dir[0]) {
		snprintf(path, sizeof(path), "%s/cursor.shapes", dir);
		n = slurp(path, text, sizeof(text));
		if (n >= 0 &&
		    pointer_shapes_parse(text, (size_t)n, &s->pshapes, err) == 0)
			return;
		if (n >= 0)
			fprintf(stderr, "cursor: %s: %s\n", path, err);
	}
	snprintf(path, sizeof(path), "%s/cursor.shapes", art_system_dir());
	n = slurp(path, text, sizeof(text));
	if (n < 0) {
		fprintf(stderr, "cursor: %s: cannot read it\n", path);
		s->pshapes.grid = 0;
		return;
	}
	if (pointer_shapes_parse(text, (size_t)n, &s->pshapes, err) < 0) {
		fprintf(stderr, "cursor: %s: %s\n", path, err);
		s->pshapes.grid = 0;
	}
}

static void drop(struct server *s) {
	for (int k = 0; k < POINTER_SHAPES; k++) {
		pixbuf_drop(s->pbuf[k]);
		s->pbuf[k] = NULL;
	}
}

static struct pixbuf *from_png(struct server *s, enum pointer_shape k, int size,
                               int *hx, int *hy) {
	static char data[CURSOR_PNG_MAX];
	char path[POINTER_PATH_MAX + 64];
	const char *err;
	int w, h;
	snprintf(path, sizeof(path), "%s/%s.png", s->pconf.dir, pointer_name(k));
	long n = slurp(path, data, sizeof(data));
	if (n <= 0)
		return NULL;
	struct tdraw_image *im = tdraw_image_decode(data, (size_t)n, &err);
	if (!im) {
		fprintf(stderr, "cursor: %s: %s\n", path, err);
		return NULL;
	}
	tdraw_image_size(im, &w, &h);
	int bw = h > 0 ? (int)lround((double)w * size / h) : size;
	struct pixbuf *b = pixbuf_new(bw > 0 ? bw : 1, size);
	if (b) {
		memset(b->px, 0, b->stride * (size_t)size);
		tdraw_image_fit(b->canvas, im, 0, 0, bw, size);
		*hx = h > 0 ? s->pconf.hot[k][0] * size / h : 0;
		*hy = h > 0 ? s->pconf.hot[k][1] * size / h : 0;
	}
	tdraw_image_free(im);
	return b;
}

static struct pixbuf *from_shapes(struct server *s, enum pointer_shape k,
                                  int size, int *hx, int *hy) {
	const struct pointer_shapes *p = &s->pshapes;
	int t = size / 24 > 1 ? size / 24 : 1, side = size + 2 * t;
	float f = (float)size / (float)p->grid, xy[2 * POINTER_POINTS];
	if (!p->grid)
		return NULL;
	struct pixbuf *b = pixbuf_new(side, side);
	if (!b)
		return NULL;
	memset(b->px, 0, b->stride * (size_t)side);
	uint32_t fill = colors_named(s->theme, s->pconf.fill, CURSOR_FILL);
	uint32_t line = colors_named(s->theme, s->pconf.outline, CURSOR_LINE);
	struct tdraw_pen edge = {line, (float)(2 * t), 1}, body = {fill, 0, 1};
	for (int pass = 0; pass < 2; pass++)
		for (int i = 0; i < p->s[k].npoly; i++) {
			const struct pointer_poly *q = &p->s[k].poly[i];
			for (int j = 0; j < 2 * q->n; j++)
				xy[j] = roundf(q->xy[j] * f) + (float)t;
			tdraw_polygon(b->canvas, xy, q->n, pass ? &body : &edge);
		}
	*hx = (int)roundf((float)p->s[k].hot[0] * f) + t;
	*hy = (int)roundf((float)p->s[k].hot[1] * f) + t;
	return b;
}

static int size_here(struct server *s) {
	struct wlr_output *o = wlr_output_layout_output_at(
	    s->output_layout, s->cursor->x, s->cursor->y);
	int w = 0, h = 0;
	if (o)
		wlr_output_effective_resolution(o, &w, &h);
	return pointer_size(h > 0 ? h : 1080);
}

static void build(struct server *s, int size) {
	drop(s);
	for (int k = 0; k < POINTER_SHAPES; k++) {
		int hx = 0, hy = 0;
		struct pixbuf *b =
		    s->pconf.png ? from_png(s, (enum pointer_shape)k, size, &hx, &hy)
		                 : NULL;
		if (!b)
			b = from_shapes(s, (enum pointer_shape)k, size, &hx, &hy);
		s->pbuf[k] = b;
		s->phot[k][0] = hx;
		s->phot[k][1] = hy;
	}
	s->psize = size;
}

static void apply(struct server *s) {
	struct pixbuf *b = s->pbuf[s->pshape];
	if (b)
		wlr_cursor_set_buffer(s->cursor, &b->base, s->phot[s->pshape][0],
		                      s->phot[s->pshape][1], 1.0f);
}

void cursor_show(struct server *s, enum pointer_shape shape) {
	int size = size_here(s);
	if (size == s->psize && shape == s->pshape && !s->pclient)
		return;
	if (size != s->psize)
		build(s, size);
	s->pshape = shape;
	s->pclient = 0;
	apply(s);
}

void cursor_moved(struct server *s) {
	int size = size_here(s);
	if (size == s->psize)
		return;
	build(s, size);
	if (!s->pclient)
		apply(s);
}

void cursor_reload(struct server *s) {
	load_conf(s);
	load_shapes(s);
	build(s, size_here(s));
	if (!s->pclient)
		apply(s);
}

static void set_shape(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, set_shape);
	struct wlr_cursor_shape_manager_v1_request_set_shape_event *e = data;
	if (!e->seat_client ||
	    e->seat_client != s->seat->pointer_state.focused_client)
		return;
	cursor_show(s, pointer_of(wlr_cursor_shape_v1_name(e->shape)));
}

int cursor_init(struct server *s) {
	s->shape_mgr = wlr_cursor_shape_manager_v1_create(s->display, 1);
	if (!s->shape_mgr)
		return -1;
	s->set_shape.notify = set_shape;
	wl_signal_add(&s->shape_mgr->events.request_set_shape, &s->set_shape);
	load_conf(s);
	load_shapes(s);
	s->psize = 0;
	return 0;
}

void cursor_finish(struct server *s) {
	if (s->shape_mgr)
		wl_list_remove(&s->set_shape.link);
	s->shape_mgr = NULL;
	drop(s);
}
