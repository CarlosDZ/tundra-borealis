#ifndef TUNDRA_MOTION_H
#define TUNDRA_MOTION_H

#include <stdint.h>

#include "anim.h"

#define MOTION_SLIDE_MS 150
#define MOTION_BOUNCE_MS 240
#define MOTION_BOUNCE 0.04
#define MOTION_RUBBER 0.25
#define MOTION_FRAME_MS 16
#define MOTION_MOVE_MS 150
#define MOTION_CENTRE_MS 90
#define MOTION_EDGE_MS 150

struct motion {
	int cur, out;
	double cx0, cy0, ox0, oy0, ox1, oy1;
	struct anim p;
	int bounce_x, bounce_y;
	uint64_t bounce_at, bounce_ms;
	int dragging, drag_to, drag_x, drag_y;
	double fx, fy;
	uint64_t scale;
};

struct motion_at {
	double cx, cy, ox, oy;
	int out;
};

void motion_init(struct motion *m, int view, uint64_t scale);
void motion_go(struct motion *m, int to, int sx, int sy, uint64_t now);
void motion_bounce(struct motion *m, int sx, int sy, uint64_t now);
void motion_drag(struct motion *m, int to, int sx, int sy, double f);
void motion_release(struct motion *m, uint64_t now);
void motion_at(const struct motion *m, uint64_t now, struct motion_at *a);
int motion_busy(const struct motion *m, uint64_t now);

double motion_bump(double t);
double motion_veil(double d, double t, int closing);
double motion_dist(double x, double y, double w, double h);
void motion_away(int x, int y, int ow, int oh, int sw, int sh, int *tx,
                 int *ty);
int motion_sign(int v);

#endif
