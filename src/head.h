#ifndef TUNDRA_HEAD_H
#define TUNDRA_HEAD_H

#include <stdint.h>
#include <time.h>

#include "anim.h"
#include "grid.h"

#define HEAD_TEXT 32
#define HEAD_TOP 4
#define HEAD_SIDE 8
#define HEAD_BORDER 2
#define HEAD_RADIUS 8
#define HEAD_CELLS GRID_SIDE
#define HEAD_IND 2
#define HEAD_HOLD_MS 3000
#define HEAD_SLIDE_MS 150
#define HEAD_FRAME_MS 16
#define HEAD_LOW 20
#define HEAD_ROWS 7

int head_target(int screen_h);

int head_pad(int line);
int head_height(int line);
int head_outer(int line);
int head_space(int line);

void head_place(struct grid_pos p, char out[HEAD_TEXT]);

void head_clock(const struct tm *tm, char out[HEAD_TEXT]);
size_t head_date_len(const char *clock);
const char *head_time(const char *clock);

time_t head_next_minute(time_t now);

struct head_widths {
	int ink_top, ink_h, cell, cell_gap, cell_after;
	int place, date, gap, time, num, net, n;
	int icon[HEAD_IND];
};

struct head_layout {
	int y, place_x;
	int cell_x, cell_y, cell, cell_gap, cell_k;
	int date_x, time_x, clock_end;
	int net_x, num_w;
	int icon_x[HEAD_IND], num_x[HEAD_IND];
};

void head_layout(int w, int line, const struct head_widths *in,
                 struct head_layout *l);

int head_fit(int line, int side);
int head_between(int left, int right, int w);

struct head_num {
	int value, known, sticky;
	uint64_t until;
	struct anim slide;
};

void head_num_init(struct head_num *n);
void head_num_feed(struct head_num *n, int value, int sticky, uint64_t now);
int head_num_wake(struct head_num *n, uint64_t now);
double head_num_at(const struct head_num *n, uint64_t now);
int head_battery_sticky(int battery, int charging);

#endif
