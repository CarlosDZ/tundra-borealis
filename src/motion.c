#include <math.h>

#include "motion.h"

int motion_sign(int v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

double motion_bump(double t) {
	if (t <= 0 || t >= 1)
		return 0;
	if (t < 0.3)
		return anim_ease_out(t / 0.3);
	double u = (t - 0.3) / 0.7;
	return 1 - u * u * (3 - 2 * u);
}

void motion_init(struct motion *m, int view, uint64_t scale) {
	*m = (struct motion){.cur = view, .out = -1, .drag_to = -1};
	m->scale = scale ? scale : 1;
	anim_set(&m->p, 1);
}

static double lerp(double a, double b, double e) { return a + (b - a) * e; }

static double bounce_of(const struct motion *m, uint64_t now) {
	if (!m->bounce_ms || now < m->bounce_at)
		return 0;
	return MOTION_BOUNCE *
	       motion_bump((double)(now - m->bounce_at) / (double)m->bounce_ms);
}

void motion_at(const struct motion *m, uint64_t now, struct motion_at *a) {
	if (m->dragging) {
		double f = m->drag_to < 0 ? m->fx * MOTION_RUBBER : m->fx;
		double g = m->drag_to < 0 ? m->fy * MOTION_RUBBER : m->fy;
		a->cx = f;
		a->cy = g;
		a->out = m->drag_to;
		a->ox = m->drag_x + f;
		a->oy = m->drag_y + g;
		return;
	}
	double e = anim_value(&m->p, now), b = bounce_of(m, now);
	a->cx = lerp(m->cx0, 0, e) - m->bounce_x * b;
	a->cy = lerp(m->cy0, 0, e) - m->bounce_y * b;
	a->out = anim_running(&m->p, now) ? m->out : -1;
	a->ox = lerp(m->ox0, m->ox1, e);
	a->oy = lerp(m->oy0, m->oy1, e);
}

int motion_busy(const struct motion *m, uint64_t now) {
	return m->dragging || anim_running(&m->p, now) ||
	       (m->bounce_ms && now < m->bounce_at + m->bounce_ms);
}

static void start(struct motion *m, uint64_t now) {
	anim_set(&m->p, 0);
	anim_to(&m->p, 1, now, MOTION_SLIDE_MS * m->scale);
	m->bounce_ms = 0;
	m->dragging = 0;
}

void motion_go(struct motion *m, int to, int sx, int sy, uint64_t now) {
	struct motion_at a;
	motion_at(m, now, &a);
	m->out = m->cur;
	m->ox0 = a.cx;
	m->oy0 = a.cy;
	m->ox1 = -sx;
	m->oy1 = -sy;
	m->cur = to;
	m->cx0 = sx + a.cx;
	m->cy0 = sy + a.cy;
	start(m, now);
}

void motion_bounce(struct motion *m, int sx, int sy, uint64_t now) {
	if (m->dragging)
		return;
	m->bounce_x = sx;
	m->bounce_y = sy;
	m->bounce_at = now;
	m->bounce_ms = MOTION_BOUNCE_MS * m->scale;
}

void motion_drag(struct motion *m, int to, int sx, int sy, double f) {
	m->dragging = 1;
	m->drag_to = to;
	m->drag_x = sx;
	m->drag_y = sy;
	m->fx = -sx * f;
	m->fy = -sy * f;
	m->bounce_ms = 0;
	anim_set(&m->p, 1);
}

void motion_release(struct motion *m, uint64_t now) {
	struct motion_at a;
	if (!m->dragging)
		return;
	motion_at(m, now, &a);
	m->out = a.out;
	m->ox0 = a.ox;
	m->oy0 = a.oy;
	m->ox1 = m->drag_x;
	m->oy1 = m->drag_y;
	m->cx0 = a.cx;
	m->cy0 = a.cy;
	start(m, now);
}

double motion_veil(double d, double t, int closing) {
	d = d < 0 ? 0 : d > 1 ? 1 : d;
	double span = MOTION_EDGE_MS - MOTION_CENTRE_MS;
	double u = t / (MOTION_CENTRE_MS + span * (closing ? 1 - d : d));
	if (u <= 0)
		return closing ? 0 : 1;
	if (u >= 1)
		return closing ? 1 : 0;
	return closing ? u * u * u : (1 - u) * (1 - u) * (1 - u);
}

double motion_dist(double x, double y, double w, double h) {
	double nx = w > 0 ? (2 * x - w) / w : 0, ny = h > 0 ? (2 * y - h) / h : 0;
	return sqrt(nx * nx + ny * ny) / sqrt(2);
}

void motion_away(int x, int y, int ow, int oh, int sw, int sh, int *tx,
                 int *ty) {
	int cx = x + ow / 2, cy = y + oh / 2;
	int left = cx, right = sw - cx, bottom = sh - cy;
	*tx = x;
	*ty = y;
	if (left <= right && left <= bottom)
		*tx = -ow;
	else if (right <= bottom)
		*tx = sw;
	else
		*ty = sh;
}
