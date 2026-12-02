#include <math.h>

#include "anim.c"
#include "motion.c"
#include "test.h"

static int near(double a, double b) { return a - b < 1e-6 && b - a < 1e-6; }

int main(void) {
	struct motion m;
	struct motion_at a;

	motion_init(&m, 0, 1);
	motion_at(&m, 1000, &a);
	CHECK(a.out == -1 && near(a.cx, 0) && near(a.cy, 0) &&
	          !motion_busy(&m, 1000),
	      "at rest, the canvas in its place and nothing else");

	motion_go(&m, 4, 1, 0, 1000);
	motion_at(&m, 1000, &a);
	CHECK(a.out == 0 && near(a.cx, 1) && near(a.ox, 0),
	      "going right, the new canvas starts a screen to the right");
	motion_at(&m, 1075, &a);
	CHECK(a.cx > 0 && a.cx < 0.5 && near(a.ox, a.cx - 1),
	      "both move together, braking: past half at half the time");
	motion_at(&m, 1150, &a);
	CHECK(a.out == -1 && near(a.cx, 0) && !motion_busy(&m, 1150),
	      "in 150 ms it is in place and the old one gone");

	motion_go(&m, 5, 0, 1, 2000);
	motion_at(&m, 2050, &a);
	double was = a.cy;
	motion_go(&m, 6, 0, 1, 2050);
	motion_at(&m, 2050, &a);
	CHECK(a.out == 5 && near(a.oy, was) && near(a.cy, 1 + was),
	      "a key during a slide acts at once; the slide picks up from there");

	motion_bounce(&m, -1, 0, 3000);
	motion_at(&m, 3060, &a);
	CHECK(
	    a.cx > 0 && a.cx <= MOTION_BOUNCE + 1e-9 && a.out == -1,
	    "at the left edge the canvas leans the way it would go, and no other");
	motion_at(&m, 3240, &a);
	CHECK(near(a.cx, 0) && !motion_busy(&m, 3240), "and comes back");

	motion_drag(&m, 7, 1, 0, 0.3);
	motion_at(&m, 4000, &a);
	CHECK(near(a.cx, -0.3) && a.out == 7 && near(a.ox, 0.7),
	      "a swipe moves the canvas with it, the next one beside");
	motion_release(&m, 4000);
	motion_at(&m, 4000, &a);
	CHECK(near(a.cx, -0.3) && a.out == 7, "let go short, it starts back");
	motion_at(&m, 4150, &a);
	CHECK(near(a.cx, 0) && a.out == -1, "and settles where it was");

	motion_drag(&m, 7, 1, 0, 0.5);
	motion_go(&m, 7, 1, 0, 5000);
	motion_at(&m, 5000, &a);
	CHECK(a.out == 6 && near(a.ox, -0.5) && near(a.cx, 0.5),
	      "let go far enough, the slide goes on from the finger");

	motion_drag(&m, -1, 0, 1, 0.4);
	motion_at(&m, 6000, &a);
	CHECK(near(a.cy, -0.4 * MOTION_RUBBER) && a.out == -1,
	      "towards no canvas, it gives only a little");

	motion_init(&m, 0, 20);
	motion_go(&m, 1, 1, 0, 0);
	CHECK(motion_busy(&m, 2999) && !motion_busy(&m, 3000),
	      "the tests can slow it down");
	CHECK(near(motion_veil(0, 0, 0), 1) && near(motion_veil(0, 90, 0), 0) &&
	          motion_veil(1, 90, 0) > 0 && near(motion_veil(1, 150, 0), 0),
	      "a new window shows its centre at 90 ms and its edges at 150 ms");
	CHECK(motion_veil(0, 45, 0) < motion_veil(1, 45, 0),
	      "the centre always ahead of the edges");
	CHECK(near(motion_veil(1, 90, 1), 1) && motion_veil(0, 90, 1) < 1 &&
	          near(motion_veil(0, 150, 1), 1) && near(motion_veil(0, 0, 1), 0),
	      "closing, the other way: the edges go first, the centre last");
	CHECK(near(motion_dist(50, 25, 100, 50), 0) &&
	          near(motion_dist(0, 0, 100, 50), 1) &&
	          near(motion_dist(100, 25, 100, 50), sqrt(0.5)),
	      "the distance from the centre, 1 at the corners");
	{
		int tx, ty;
		motion_away(10, 40, 600, 600, 1280, 720, &tx, &ty);
		CHECK(tx == -600 && ty == 40,
		      "a window on the left leaves by the left");
		motion_away(700, 40, 500, 600, 1280, 720, &tx, &ty);
		CHECK(tx == 1280 && ty == 40, "one on the right, by the right");
		motion_away(100, 500, 1080, 200, 1280, 720, &tx, &ty);
		CHECK(tx == 100 && ty == 720,
		      "a wide one near the bottom, by the bottom, never the top");
	}
	CHECK(near(motion_bump(0), 0) && near(motion_bump(0.3), 1) &&
	          near(motion_bump(1), 0),
	      "a bounce goes out fast and comes back");
	return test_summary();
}
