#include "round.c"
#include "test.h"

#define R 8
#define BG 0xff0f1417u
#define LINE 0xff5c96ffu

static uint32_t at(enum round_corner c, int x, int y) {
	uint32_t px[R * R];
	round_corner(R, 2, BG, LINE, c, px);
	return px[y * R + x];
}

int main(void) {
	CHECK(at(ROUND_TL, 0, 0) == BG, "the very corner is the background");
	CHECK(at(ROUND_TL, 3, 2) == LINE && at(ROUND_TL, 2, 3) == LINE,
	      "the arc is the line");
	CHECK(at(ROUND_TL, 7, 7) == 0 && at(ROUND_TL, 3, 7) == 0,
	      "inside the arc the window shows through");
	CHECK(at(ROUND_TL, 0, 7) == LINE && at(ROUND_TL, 1, 7) == LINE,
	      "the arc meets the straight line, as wide");
	uint32_t edge = at(ROUND_TL, 2, 2);
	CHECK(edge != BG && edge != LINE && edge >> 24 == 0xff,
	      "the outer edge of the arc is smoothed, and opaque");
	uint32_t in = at(ROUND_TL, 4, 3);
	CHECK(in >> 24 > 0 && in >> 24 < 0xff,
	      "the inner edge lets the window show in part");
	CHECK(at(ROUND_TR, R - 1, 0) == BG && at(ROUND_BL, 0, R - 1) == BG &&
	          at(ROUND_BR, R - 1, R - 1) == BG &&
	          at(ROUND_TR, R - 4, 2) == LINE &&
	          at(ROUND_BR, R - 4, R - 3) == LINE,
	      "the other corners are its mirrors");
	{
		uint32_t px[R * R];
		round_corner(R, 2, 0x80ffffffu, LINE, ROUND_TL, px);
		CHECK(px[0] == 0x80808080u, "a translucent background, premultiplied");
	}
	return test_summary();
}
