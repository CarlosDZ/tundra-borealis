#ifdef TUNDRA_BOREALIS_TEST
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <tundra/draw.h>
#include <unistd.h>
#include <wlr/backend/headless.h>
#include <wlr/backend/multi.h>
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/interfaces/wlr_pointer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>

#include "cursor.h"
#include "fill.h"
#include "flare.h"
#include "header.h"
#include "input.h"
#include "lid.h"
#include "outputs.h"
#include "pixbuf.h"
#include "sleep.h"
#include "testsock.h"
#include "veil.h"
#include "views.h"
#include "xdg.h"

#define TESTSOCK_NAME "borealis-test"
#define TESTSOCK_LINE 256

static const struct wlr_keyboard_impl keyboard_impl = {.name = "test"};
static const struct wlr_pointer_impl pointer_impl = {.name = "test"};
static struct wlr_keyboard keyboard;
static struct wlr_pointer pointer;
static int devices;

static int listen_fd = -1;
static struct wl_event_source *source;
static char path[sizeof(((struct sockaddr_un *)0)->sun_path)];

static char type_of(struct server *s, unsigned int id) {
	int c = desk_find(&s->desk, id);
	if (c < 0)
		return '-';
	if (s->desk.fixed[c])
		return 'F';
	for (int i = 0; i < s->desk.canvas[c].n; i++)
		if (s->desk.canvas[c].w[i].id == id)
			return s->desk.canvas[c].w[i].type;
	return '-';
}

static const char *app_of(struct window *w) {
	const char *app = w ? w->toplevel->app_id : NULL;
	return app && *app ? app : "-";
}

static void list_windows(struct server *s, FILE *f) {
	struct window *w;
	wl_list_for_each(w, &s->windows, link) {
		struct window *root = xdg_root(w);
		if (!root->placed || !w->toplevel->base->surface->mapped)
			continue;
		struct grid_pos p = desk_pos(desk_find(&s->desk, root->id));
		struct wlr_box g = w->toplevel->base->geometry;
		int sw = g.width < w->box.width ? g.width : w->box.width;
		int sh = g.height < w->box.height ? g.height : w->box.height;
		char type = w->parent ? 'D' : type_of(s, w->id);
		struct wlr_box o;
		outputs_canvas_box(s, desk_find(&s->desk, root->id), &o);
		fprintf(f, "window %u %s %d%d %c %d %d %d %d %d %d %d\n", w->id,
		        app_of(w), p.h, p.d, type, o.x + w->box.x, o.y + w->box.y,
		        w->box.width, w->box.height, sw, sh, w->fullscreen);
	}
}

static void list_moving(struct server *s, FILE *f) {
	struct window *w;
	uint64_t now = views_now();
	wl_list_for_each(w, &s->windows, link) {
		if (!w->toplevel->base->surface->mapped)
			continue;
		fprintf(f, "moving %s %d %d %d %d %d\n", app_of(w), w->tree->node.x,
		        w->tree->node.y, (int)anim_value(&w->mx, now + 100000),
		        (int)anim_value(&w->my, now + 100000),
		        (int)(veil_cover(w->veil, now) * 100 + 0.5));
	}
	fprintf(f, "ghosts %d\n", veils_ghosts(s));
}

static void show_cursor(struct server *s, FILE *f) {
	const struct pixbuf *b = s->pbuf[s->pshape];
	uint32_t fill = colors_named(s->theme, s->pconf.fill, CURSOR_FILL);
	int n = 0, w = b ? b->base.width : 0, h = b ? b->base.height : 0;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			n += b->px[(size_t)y * (b->stride / 4) + (size_t)x] == fill;
	fprintf(
	    f,
	    "cursor %s size %d box %d %d client %d png %d fill %08x painted %d\n",
	    pointer_name(s->pshape), s->psize, w, h, s->pclient, s->pconf.png, fill,
	    n);
}

static void save_cursor(struct server *s, FILE *f, const char *path) {
	struct pixbuf *b = s->pbuf[s->pshape];
	void *png = NULL;
	size_t len = 0;
	FILE *out;
	if (!b ||
	    tdraw_capture(b->canvas, 0, 0, b->base.width, b->base.height, &png,
	                  &len) < 0 ||
	    !(out = fopen(path, "w"))) {
		free(png);
		fprintf(f, "error: no cursor\n");
		return;
	}
	fwrite(png, 1, len, out);
	fclose(out);
	free(png);
}

static void ask_shape(struct server *s, const char *name) {
	for (uint32_t v = 1; v < 64; v++) {
		const char *n = wlr_cursor_shape_v1_name(v);
		if (!n || strcmp(n, name))
			continue;
		struct wlr_cursor_shape_manager_v1_request_set_shape_event e = {
		    .seat_client = s->seat->pointer_state.focused_client, .shape = v};
		wl_signal_emit_mutable(&s->shape_mgr->events.request_set_shape, &e);
		return;
	}
}

static void show_output(struct server *s, FILE *f, const char *role,
                        struct wlr_output *o) {
	struct wlr_box b = {0};
	if (o)
		wlr_output_layout_get_box(s->output_layout, o, &b);
	fprintf(f, " %s %d %d %d %d", role, b.x, b.y, b.width, b.height);
}

static void show_screens(struct server *s, FILE *f) {
	static const char *modes[] = {"one", "mirror", "extended"};
	fprintf(f, "screens %s", modes[s->desk.grid.screens]);
	show_output(s, f, "main", outputs_main(s));
	show_output(s, f, "second", outputs_second(s));
	fprintf(f, "\n");
}

static void show_header(struct server *s, FILE *f, const char *role,
                        struct wlr_output *o) {
	struct header *h = o ? outputs_header(s, o) : NULL;
	struct header_info i;
	if (!h)
		return;
	header_info(h, &i);
	fprintf(f, "header %s %d %d %d %d %d %d %s\t%s\t%s\t%x\n", role, i.x, i.y,
	        i.w, i.h, i.line, i.shown, i.font, i.place, i.clock, i.cells);
}

static void show_nums(struct server *s, FILE *f) {
	struct header *h = outputs_header(s, outputs_main(s));
	const struct status *st = &s->status;
	struct header_info i;
	uint64_t now = status_now();
	if (!h)
		return;
	header_info(h, &i);
	fprintf(f, "nums battery %d %d brightness %d %d icons", st->num[0].value,
	        (int)(head_num_at(&st->num[0], now) * 100 + 0.5), st->num[1].value,
	        (int)(head_num_at(&st->num[1], now) * 100 + 0.5));
	for (int k = 0; k < i.n; k++)
		fprintf(f, " %d", i.icon_x[k]);
	fprintf(f, " net %d ring %d %d\n", i.net_x, ring_shown(i.ring),
	        ring_intensity(i.ring, now));
}

static void show_colors(struct server *s, FILE *f) {
	const struct colors *c = &s->colors;
	fprintf(f,
	        "colors background %08x surface %08x text %08x dim %08x border "
	        "%08x focus %08x accent %08x alert %08x warn %08x ok %08x fallen "
	        "%08x\n",
	        c->background, c->surface, c->text, c->dim, c->border, c->focus,
	        c->accent, c->alert, c->warn, c->ok, c->fallen);
}

static int ink(struct server *s, int x, int w) {
	struct header *h = outputs_header(s, outputs_main(s));
	struct header_info i;
	int n = 0;
	if (!h)
		return -1;
	header_info(h, &i);
	uint32_t back = header_pixel(h, 0, 0);
	for (int y = 0; y < i.h; y++)
		for (int c = x; c < x + w && c < i.w; c++)
			n += header_pixel(h, c, y) != back;
	return n;
}

static int count(struct server *s, uint32_t argb) {
	struct header *h = outputs_header(s, outputs_main(s));
	struct header_info i;
	int n = 0;
	if (!h)
		return -1;
	header_info(h, &i);
	for (int y = 0; y < i.h; y++)
		for (int x = 0; x < i.w; x++)
			n += header_pixel(h, x, y) == argb;
	return n;
}

static void list_fills(struct server *s, FILE *f) {
	static const char *kinds[] = {"empty", "free", "fallen"};
	struct fill_info i;
	for (int c = 0; c < DESK_CANVASES; c++) {
		struct grid_pos p = desk_pos(c);
		int x, y;
		server_canvas_origin(s, c, &x, &y);
		for (int k = 0; fill_info(s, c, k, &i) == 0; k++)
			fprintf(f, "fill %d%d %s %s %d %d %d %d %d %d %d %d %u %d\n", p.h,
			        p.d, kinds[i.kind], i.name, x + i.r.x, y + i.r.y, i.r.w,
			        i.r.h, i.w, i.h, i.scale, i.in_view, i.frames, i.opacity);
	}
}

static void show_status(struct server *s, FILE *f) {
	const struct status *st = &s->status;
	fprintf(f, "status battery %d %s %d brightness %d %s %d\n",
	        st->power.battery, st->battery_state ? st->battery_state : "-",
	        st->battery.art != NULL, st->power.brightness,
	        st->brightness_state ? st->brightness_state : "-",
	        st->brightness.art != NULL);
}

static void find_headless(struct wlr_backend *b, void *data) {
	if (wlr_backend_is_headless(b))
		*(struct wlr_backend **)data = b;
}

static int plug(struct server *s) {
	struct wlr_backend *headless = NULL;
	wlr_multi_for_each_backend(s->backend, find_headless, &headless);
	return headless && wlr_headless_add_output(headless, 1280, 720) ? 0 : -1;
}

static int unplug(struct server *s) {
	struct wlr_output *o = outputs_second(s);
	if (!o)
		return -1;
	wlr_output_destroy(o);
	return 0;
}

static int unplug_all(struct server *s) {
	struct wlr_output *o;
	while ((o = outputs_main(s)))
		wlr_output_destroy(o);
	return 0;
}

static void list_fixed(struct server *s, FILE *f) {
	for (int c = 0; c < DESK_CANVASES; c++) {
		if (!s->desk.fixed[c])
			continue;
		struct grid_pos p = desk_pos(c);
		for (int i = 0; i < s->desk.fixed[c]->n; i++) {
			struct fixed_run *r = &s->runs[c][i];
			fprintf(f, "fixed %d%d %s %s %u\n", p.h, p.d,
			        s->desk.fixed[c]->p[i].name,
			        r->covered  ? "covered"
			        : r->client ? "running"
			                    : "starting",
			        s->desk.pinned[c][i]);
		}
	}
}

static void list_popups(struct server *s, FILE *f) {
	struct popup *p;
	wl_list_for_each(p, &s->popups, link) {
		int x, y;
		if (!p->xdg_popup->base->surface->mapped ||
		    !wlr_scene_node_coords(&p->tree->node, &x, &y))
			continue;
		struct wlr_box g = p->xdg_popup->base->geometry;
		fprintf(f, "popup %s %d %d %d %d\n", app_of(xdg_popup_owner(p)), x, y,
		        g.width, g.height);
	}
}

static uint32_t now_msec(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void show_focus(struct server *s, FILE *f) {
	struct grid_pos p = s->desk.grid.focus;
	fprintf(f, "focus %u %s %d%d\n", s->active ? s->active->id : 0,
	        app_of(s->active), p.h, p.d);
}

static void frame(void) {
	wl_signal_emit_mutable(&pointer.events.frame, &pointer);
}

static int key(int code, const char *how) {
	struct wlr_keyboard_key_event e = {.time_msec = now_msec(),
	                                   .keycode = (uint32_t)code,
	                                   .update_state = true};
	if (strcmp(how, "down") == 0)
		e.state = WL_KEYBOARD_KEY_STATE_PRESSED;
	else if (strcmp(how, "up") == 0)
		e.state = WL_KEYBOARD_KEY_STATE_RELEASED;
	else
		return -1;
	wlr_keyboard_notify_key(&keyboard, &e);
	return 0;
}

static void move(struct server *s, double x, double y) {
	struct wlr_pointer_motion_event e = {
	    .pointer = &pointer,
	    .time_msec = now_msec(),
	    .delta_x = x - s->cursor->x,
	    .delta_y = y - s->cursor->y,
	};
	e.unaccel_dx = e.delta_x;
	e.unaccel_dy = e.delta_y;
	wl_signal_emit_mutable(&pointer.events.motion, &e);
	frame();
}

static int button(const char *how, const char *which) {
	struct wlr_pointer_button_event e = {
	    .pointer = &pointer,
	    .time_msec = now_msec(),
	    .button = !*which || strcmp(which, "left") == 0 ? BTN_LEFT
	              : strcmp(which, "middle") == 0        ? BTN_MIDDLE
	              : strcmp(which, "right") == 0         ? BTN_RIGHT
	                                                    : 0};
	if (!e.button)
		return -1;
	if (strcmp(how, "down") == 0)
		e.state = WL_POINTER_BUTTON_STATE_PRESSED;
	else if (strcmp(how, "up") == 0)
		e.state = WL_POINTER_BUTTON_STATE_RELEASED;
	else
		return -1;
	wl_signal_emit_mutable(&pointer.events.button, &e);
	frame();
	return 0;
}

static void scroll(double value) {
	struct wlr_pointer_axis_event e = {
	    .pointer = &pointer,
	    .time_msec = now_msec(),
	    .source = WL_POINTER_AXIS_SOURCE_FINGER,
	    .orientation = WL_POINTER_AXIS_VERTICAL_SCROLL,
	    .relative_direction = WL_POINTER_AXIS_RELATIVE_DIRECTION_IDENTICAL,
	    .delta = value,
	};
	wl_signal_emit_mutable(&pointer.events.axis, &e);
	frame();
}

static void swipe_part(int part, unsigned int fingers, double dx, double dy) {
	uint32_t t = now_msec();
	struct wlr_pointer_swipe_begin_event b = {&pointer, t, fingers};
	struct wlr_pointer_swipe_update_event u = {&pointer, t, fingers, dx, dy};
	struct wlr_pointer_swipe_end_event e = {&pointer, t, false};
	if (part == 0)
		wl_signal_emit_mutable(&pointer.events.swipe_begin, &b);
	else if (part == 1)
		wl_signal_emit_mutable(&pointer.events.swipe_update, &u);
	else
		wl_signal_emit_mutable(&pointer.events.swipe_end, &e);
}

static void swipe(unsigned int fingers, double dx, double dy) {
	swipe_part(0, fingers, 0, 0);
	swipe_part(1, fingers, dx, dy);
	swipe_part(2, fingers, 0, 0);
}

static void show_motion(struct server *s, FILE *f) {
	struct motion_at a;
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	uint64_t now = (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
	motion_at(&s->motion, now, &a);
	fprintf(f, "motion cur %d out %d busy %d at %.3f %.3f out_at %.3f %.3f\n",
	        s->motion.cur, a.out, motion_busy(&s->motion, now), a.cx, a.cy,
	        a.ox, a.oy);
	for (int c = 0; c < DESK_CANVASES; c++) {
		struct wlr_scene_node *n = &s->canvas[c]->node;
		struct grid_pos p = desk_pos(c);
		if (n->enabled)
			fprintf(f, "canvas %d%d %d %d\n", p.h, p.d, n->x, n->y);
	}
}

static void show_corner(struct server *s, FILE *f, unsigned int id) {
	struct window *w = xdg_window(s, id);
	int shown = 0, x, y, wd, h;
	if (!w) {
		fprintf(f, "corner none\n");
		return;
	}
	for (int k = 0; k < 4 && ring_shown(w->ring); k++) {
		ring_part_box(w->ring, k, &x, &y, &wd, &h);
		shown += wd > 0;
	}
	ring_part_box(w->ring, 3, &x, &y, &wd, &h);
	fprintf(f, "corner %u shown=%d br=%d,%d outside=%08x line=%08x\n", id,
	        shown, x, y, ring_pixel(w->ring, 0, 0, 0),
	        ring_pixel(w->ring, 0, 3, 2));
}

static void show_borders(struct server *s, FILE *f) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	uint64_t now = (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
	unsigned int id = s->desk.focus[desk_index(s->desk.grid.focus)];
	struct window *w = id ? xdg_window(s, id) : NULL;
	int x, y, wd, h, sx = 0;
	if (w)
		ring_part_box(w->ring, 4, &x, &y, &wd, &h), sx = wd / 2;
	fprintf(f,
	        "borders animate=%s turning=%d rot=%d fps=%d turn=%d focused=%d "
	        "unfocused=%d "
	        "window=%u intensity=%d sample=%08x\n",
	        wheel_mode_name(s->wheel.animate), s->wheel_at != 0,
	        (int)s->wheel_rot, s->wheel.fps, s->wheel.turn, s->wheel.focused,
	        s->wheel.unfocused, id, w ? ring_intensity(w->ring, now) : -1,
	        w ? ring_pixel(w->ring, 4, sx, 0) : 0);
}

static void show_lock(struct server *s, FILE *f) {
	struct wlr_surface *focused = s->seat->keyboard_state.focused_surface;
	struct wlr_session_lock_surface_v1 *ls;
	int on_lock = 0;
	if (s->lock)
		wl_list_for_each(ls, &s->lock->surfaces, link) on_lock |=
		    ls->surface == focused;
	fprintf(f, "lock locked=%d client=%d keyboard=%d\n", s->locked,
	        s->lock != NULL, on_lock);
}

static int run(struct server *s, const char *line, FILE *f) {
	char how[16];
	int code;
	unsigned int id;
	double x, y;
	unsigned int fingers;
	if (strcmp(line, "cards") == 0) {
		int x, y, w, h, in, dark;
		for (int i = 0; flare_card_info(s, i, &x, &y, &w, &h, &in, &dark) == 0;
		     i++)
			fprintf(f, "card %d %d %d %d %d %d %d\n", i, x, y, w, h, in, dark);
		fprintf(f, "cards kb %d\n", s->flare_kb);
		return 0;
	}
	if (strcmp(line, "curtain") == 0) {
		uint64_t now = views_now();
		fprintf(f, "curtain %d then %d locked %d shown %d locker %d\n",
		        (int)(anim_value(&s->curtain, now) * 100 + 0.5),
		        s->curtain_then, s->locked, s->lock_shown, s->locker != NULL);
		return 0;
	}
	if (strcmp(line, "cursor") == 0) {
		show_cursor(s, f);
		return 0;
	}
	if (strncmp(line, "cursor-png ", 11) == 0) {
		save_cursor(s, f, line + 11);
		return 0;
	}
	if (strncmp(line, "cursor-shape ", 13) == 0) {
		ask_shape(s, line + 13);
		return 0;
	}
	if (strcmp(line, "head-away") == 0) {
		struct header *h = outputs_header(s, outputs_main(s));
		struct header_info i;
		if (h) {
			header_info(h, &i);
			fprintf(f, "head-away %d %d\n", i.away, i.tree_y);
		}
		return 0;
	}
	if (strcmp(line, "moving") == 0) {
		list_moving(s, f);
		return 0;
	}
	if (strcmp(line, "windows") == 0) {
		list_windows(s, f);
		return 0;
	}
	if (strcmp(line, "screens") == 0) {
		show_screens(s, f);
		return 0;
	}
	if (strcmp(line, "plug") == 0)
		return plug(s);
	if (strcmp(line, "unplug") == 0)
		return unplug(s);
	if (strcmp(line, "unplug all") == 0)
		return unplug_all(s);
	if (strcmp(line, "fixed") == 0) {
		list_fixed(s, f);
		return 0;
	}
	if (strcmp(line, "popups") == 0) {
		list_popups(s, f);
		return 0;
	}
	if (strcmp(line, "focus") == 0) {
		show_focus(s, f);
		return 0;
	}
	if (strcmp(line, "lock") == 0) {
		show_lock(s, f);
		return 0;
	}
	if (strcmp(line, "lid close") == 0 || strcmp(line, "lid open") == 0) {
		sleep_lid(s, line[4] == 'c');
		return 0;
	}
	if (strcmp(line, "sleep going") == 0 || strcmp(line, "sleep done") == 0) {
		sleep_prepare(s, line[6] == 'g');
		return 0;
	}
	if (strcmp(line, "flare") == 0) {
		struct wlr_surface *k = s->seat->keyboard_state.focused_surface;
		int right = 0, top = 0;
		flare_at(s, &right, &top);
		fprintf(f,
		        "flare client=%d bound=%d surfaces=%d keyboard=%d runs=%u at "
		        "%d %d\n",
		        s->flare != NULL, s->flare_res != NULL, flare_surfaces(s),
		        k != NULL && k == flare_keyboard(s), s->flare_runs, right, top);
		return 0;
	}
	if (strcmp(line, "borders") == 0) {
		show_borders(s, f);
		return 0;
	}
	if (sscanf(line, "intensity %u", &id) == 1) {
		struct window *w = xdg_window(s, id);
		struct timespec t;
		clock_gettime(CLOCK_MONOTONIC, &t);
		fprintf(f, "intensity %u %d\n", id,
		        w ? ring_intensity(w->ring, (uint64_t)t.tv_sec * 1000 +
		                                        (uint64_t)t.tv_nsec / 1000000)
		          : -1);
		return 0;
	}
	if (sscanf(line, "corner %u", &id) == 1) {
		show_corner(s, f, id);
		return 0;
	}
	if (strcmp(line, "power") == 0) {
		fprintf(f, "power mode=%s suspends=%u releases=%u\n",
		        lid_state((enum lid_mode)s->lid_mode), s->suspends,
		        s->releases);
		return 0;
	}
	if (strcmp(line, "header") == 0) {
		show_header(s, f, "main", outputs_main(s));
		show_header(s, f, "second", outputs_second(s));
		return 0;
	}
	unsigned int argb;
	if (sscanf(line, "count %x", &argb) == 1) {
		fprintf(f, "count %d\n", count(s, argb));
		return 0;
	}
	if (strcmp(line, "fills") == 0) {
		list_fills(s, f);
		return 0;
	}
	if (strcmp(line, "background") == 0) {
		struct wlr_output *o = outputs_main(s);
		int w = 0, h = 0;
		if (o)
			wlr_output_effective_resolution(o, &w, &h);
		fprintf(f, "background %08x %08x %08x\n",
		        outputs_background_at(s, o, 0),
		        outputs_background_at(s, o, h / 2),
		        outputs_background_at(s, o, h - 1));
		return 0;
	}
	if (strcmp(line, "nums") == 0) {
		show_nums(s, f);
		return 0;
	}
	if (strcmp(line, "status") == 0) {
		show_status(s, f);
		return 0;
	}
	if (strcmp(line, "uevent") == 0) {
		status_update(s);
		return 0;
	}
	if (strcmp(line, "colors") == 0) {
		show_colors(s, f);
		return 0;
	}
	if (sscanf(line, "ink %lf %lf", &x, &y) == 2) {
		fprintf(f, "ink %d\n", ink(s, (int)x, (int)y));
		return 0;
	}
	if (sscanf(line, "pixel %lf %lf", &x, &y) == 2) {
		fprintf(
		    f, "pixel %08x\n",
		    header_pixel(outputs_header(s, outputs_main(s)), (int)x, (int)y));
		return 0;
	}
	if (strcmp(line, "pointer") == 0) {
		fprintf(f, "pointer %.0f %.0f %d\n", s->cursor->x, s->cursor->y,
		        s->pointer_locked);
		return 0;
	}
	if (sscanf(line, "key %d %15s", &code, how) == 2)
		return key(code, how);
	if (sscanf(line, "move %lf %lf", &x, &y) == 2) {
		move(s, x, y);
		return 0;
	}
	char which[16] = "";
	if (sscanf(line, "button %15s %15s", how, which) >= 1)
		return button(how, which);
	if (sscanf(line, "scroll %lf", &x) == 1) {
		scroll(x);
		return 0;
	}
	if (strcmp(line, "motion") == 0) {
		show_motion(s, f);
		return 0;
	}
	if (sscanf(line, "swipe-begin %u", &fingers) == 1) {
		swipe_part(0, fingers, 0, 0);
		return 0;
	}
	if (sscanf(line, "swipe-move %u %lf %lf", &fingers, &x, &y) == 3) {
		swipe_part(1, fingers, x, y);
		return 0;
	}
	if (sscanf(line, "swipe-end %u", &fingers) == 1) {
		swipe_part(2, fingers, 0, 0);
		return 0;
	}
	if (sscanf(line, "swipe %u %lf %lf", &fingers, &x, &y) == 3) {
		swipe(fingers, x, y);
		return 0;
	}
	return -1;
}

#define LATENCY_WAIT_MS 2000

static struct latency {
	int fd;
	struct timespec t0;
	struct wl_listener commit, destroy;
	struct wl_event_source *timer;
} lat = {.fd = -1};

static void latency_end(long us) {
	if (lat.fd < 0)
		return;
	char buf[64];
	int n = us >= 0 ? snprintf(buf, sizeof(buf), "latency %ld\nok\n", us)
	                : snprintf(buf, sizeof(buf), "error: no frame\n");
	if (write(lat.fd, buf, (size_t)n) < 0)
		perror("test socket error");
	close(lat.fd);
	lat.fd = -1;
	wl_list_remove(&lat.commit.link);
	wl_list_remove(&lat.destroy.link);
	wl_event_source_remove(lat.timer);
	lat.timer = NULL;
}

static void latency_commit(struct wl_listener *l, void *data) {
	(void)l, (void)data;
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	latency_end((t.tv_sec - lat.t0.tv_sec) * 1000000L +
	            (t.tv_nsec - lat.t0.tv_nsec) / 1000);
}

static void latency_gone(struct wl_listener *l, void *data) {
	(void)l, (void)data;
	latency_end(-1);
}

static int latency_timeout(void *data) {
	(void)data;
	latency_end(-1);
	return 0;
}

static int latency(struct server *s, int code, int fd) {
	if (lat.fd >= 0 || !s->active)
		return -1;
	struct wlr_surface *surface = s->active->toplevel->base->surface;
	lat.timer = wl_event_loop_add_timer(wl_display_get_event_loop(s->display),
	                                    latency_timeout, NULL);
	if (!lat.timer)
		return -1;
	wl_event_source_timer_update(lat.timer, LATENCY_WAIT_MS);
	lat.fd = fd;
	lat.commit.notify = latency_commit;
	wl_signal_add(&surface->events.commit, &lat.commit);
	lat.destroy.notify = latency_gone;
	wl_signal_add(&surface->events.destroy, &lat.destroy);
	clock_gettime(CLOCK_MONOTONIC, &lat.t0);
	key(code, "down");
	key(code, "up");
	return 0;
}

static void answer(struct server *s, int fd) {
	char line[TESTSOCK_LINE];
	size_t len = 0;
	while (len < sizeof(line) - 1) {
		ssize_t r = read(fd, line + len, 1);
		if (r <= 0 || line[len] == '\n')
			break;
		len++;
	}
	line[len] = '\0';

	int out = fcntl(fd, F_DUPFD_CLOEXEC, 0);
	int code;
	if (sscanf(line, "latency %d", &code) == 1) {
		if (out >= 0 && latency(s, code, out) < 0) {
			dprintf(out, "error: %s\n", line);
			close(out);
		}
		return;
	}
	FILE *f = out < 0 ? NULL : fdopen(out, "w");
	if (!f) {
		if (out >= 0)
			close(out);
		return;
	}
	if (run(s, line, f) == 0)
		fprintf(f, "ok\n");
	else
		fprintf(f, "error: %s\n", line);
	fclose(f);
}

static int on_accept(int fd, uint32_t mask, void *data) {
	(void)mask;
	int c = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
	if (c < 0)
		return 0;
	struct timeval tv = {1, 0};
	setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	answer(data, c);
	close(c);
	return 0;
}

int testsock_init(struct server *s) {
	const char *dir = getenv("XDG_RUNTIME_DIR");
	struct sockaddr_un a = {.sun_family = AF_UNIX};
	if (!dir || snprintf(path, sizeof(path), "%s/%s", dir, TESTSOCK_NAME) >=
	                (int)sizeof(path)) {
		fprintf(stderr, "no room for the test socket\n");
		return -1;
	}
	memcpy(a.sun_path, path, sizeof(path));
	unlink(path);
	listen_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (listen_fd < 0 ||
	    bind(listen_fd, (struct sockaddr *)&a, sizeof(a)) < 0 ||
	    listen(listen_fd, 8) < 0) {
		perror("test socket error");
		return -1;
	}
	source = wl_event_loop_add_fd(wl_display_get_event_loop(s->display),
	                              listen_fd, WL_EVENT_READABLE, on_accept, s);
	if (!source)
		return -1;
	wlr_keyboard_init(&keyboard, &keyboard_impl, "test-keyboard");
	wlr_pointer_init(&pointer, &pointer_impl, "test-pointer");
	input_add_device(s, &keyboard.base);
	input_add_device(s, &pointer.base);
	devices = 1;
	return 0;
}

void testsock_finish(void) {
	latency_end(-1);
	if (devices) {
		wlr_keyboard_finish(&keyboard);
		wlr_pointer_finish(&pointer);
		devices = 0;
	}
	if (source)
		wl_event_source_remove(source);
	if (listen_fd >= 0) {
		close(listen_fd);
		unlink(path);
	}
	source = NULL;
	listen_fd = -1;
}
#endif
