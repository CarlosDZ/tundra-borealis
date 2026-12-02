#include "anim.c"
#include "head.c"
#include "test.h"

#include <string.h>

int main(void) {
	char b[HEAD_TEXT];
	struct tm tm = {
	    .tm_year = 126, .tm_mon = 10, .tm_mday = 3, .tm_hour = 9, .tm_min = 5};
	struct head_layout l;
	struct head_num n;

	CHECK(head_target(720) == 16 && head_target(1080) == 24 &&
	          head_target(1440) == 32 && head_target(2160) == 48 &&
	          head_target(10) == 1,
	      "the line aims at 1/45 of the screen's height");
	CHECK(head_height(16) == 22 && head_height(24) == 32 &&
	          head_height(32) == 42 && head_height(48) == 64,
	      "the inside is the line and a sixth of it above and below");
	CHECK(head_outer(24) == 36 && head_space(24) == 40,
	      "with its border, and 4 px from the top of the screen");
	head_place((struct grid_pos){2, 3}, b);
	CHECK(!strcmp(b, "P3"), "the place names the depth; cells show the rest");
	head_clock(&tm, b);
	CHECK(!strcmp(b, "2026-11-03  09:05"),
	      "the clock in ISO 8601, without seconds");
	CHECK(head_date_len(b) == 10 && !strcmp(head_time(b), "09:05"),
	      "split into the date and the time");
	CHECK(head_next_minute(1795424151) == 1795424160 &&
	          head_next_minute(1795424160) == 1795424220,
	      "the next tick is at the start of the next minute");
	{
		struct head_widths in = {.ink_top = 0,
		                         .ink_h = 21,
		                         .cell = 15,
		                         .cell_gap = 6,
		                         .cell_after = 6,
		                         .place = 36,
		                         .date = 180,
		                         .gap = 36,
		                         .time = 90,
		                         .num = 90,
		                         .net = 24,
		                         .n = 2,
		                         .icon = {45, 21}};
		head_layout(1904, 24, &in, &l);
		CHECK(l.place_x == 14 && l.y == 7,
		      "the place half a line inside, its ink centred in the bar");
		CHECK(l.cell == 15 && l.cell_gap == 6 && l.cell_x == 56 &&
		          l.cell_y == 10,
		      "the cells after it, centred like the text");
		CHECK(l.date_x == 799 && l.time_x == 1015 && l.clock_end == 1105,
		      "the date and the time centred together");
		CHECK(l.icon_x[1] == 1869 && l.num_x[1] == 1773 &&
		          l.icon_x[0] == 1704 && l.num_x[0] == 1608 &&
		          l.net_x == 1560 && l.num_w == 90,
		      "each number's room left of its icon; the network's before");
		head_layout(200, 24, &in, &l);
		CHECK(l.date_x == 146,
		      "on a narrow screen the clock goes after the cells");
		in.cell = 0;
		head_layout(200, 24, &in, &l);
		CHECK(l.date_x == 62, "without cells, right after the place");
		in.ink_h = 0;
		head_layout(1904, 24, &in, &l);
		CHECK(l.y == 6, "without a font, the text a sixth of a line down");
	}
	CHECK(head_fit(24, 7) == 3 && head_fit(22, 7) == 3 &&
	          head_fit(16, 7) == 2 && head_fit(48, 7) == 6 &&
	          head_fit(3, 7) == 1 && head_fit(24, 0) == 3,
	      "one pixel of the header is a seventh of the line");
	CHECK(head_fit(24, 12) == 2,
	      "a drawing taller than the bar shrinks to fit");
	CHECK(head_between(1100, 1740, 24) == 1408 &&
	          head_between(1100, 1110, 24) == -1,
	      "the lid halfway between the clock and the indicators, or nowhere");

	head_num_init(&n);
	head_num_feed(&n, 50, 0, 1000);
	CHECK(head_num_at(&n, 1000) == 0 && head_num_wake(&n, 1000) == -1,
	      "the first reading does not show the number");
	head_num_feed(&n, 55, 0, 2000);
	CHECK(head_num_at(&n, 2000) == 0 && head_num_at(&n, 2075) > 0 &&
	          head_num_at(&n, 2075) < 1 && head_num_at(&n, 2150) == 1,
	      "a change slides it in, in 150 ms");
	CHECK(head_num_wake(&n, 2050) == HEAD_FRAME_MS &&
	          head_num_wake(&n, 2200) == 2800,
	      "frames while it slides, then a wake when it should go");
	head_num_feed(&n, 60, 0, 3000);
	CHECK(head_num_at(&n, 3000) == 1, "a new value while shown does not slide");
	CHECK(head_num_wake(&n, 5999) > 0 && head_num_at(&n, 5999) == 1,
	      "the hold counts from the last change");
	head_num_wake(&n, 6000);
	CHECK(head_num_at(&n, 6000) == 1 && head_num_at(&n, 6150) == 0,
	      "after three seconds it slides out");
	head_num_feed(&n, 60, head_battery_sticky(60, 1), 7000);
	CHECK(head_num_at(&n, 7150) == 1 && head_num_wake(&n, 20000) == -1 &&
	          head_num_at(&n, 20000) == 1,
	      "charging keeps it shown");
	CHECK(head_battery_sticky(20, 0) && !head_battery_sticky(21, 0) &&
	          !head_battery_sticky(-1, 1),
	      "and so does a battery at 20 % or less");
	head_num_feed(&n, -1, 0, 21000);
	CHECK(head_num_at(&n, 21000) == 0, "a value gone hides it at once");
	return test_summary();
}
