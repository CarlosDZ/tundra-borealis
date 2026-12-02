#include <stdio.h>
#include <string.h>

#include "head.h"

#define HEAD_DIV 45
#define HEAD_LINE_MAX 256

int head_target(int screen_h) {
	int line = screen_h / HEAD_DIV;

	return line < 1 ? 1 : line > HEAD_LINE_MAX ? HEAD_LINE_MAX : line;
}

int head_pad(int line) { return (line + 3) / 6; }

int head_height(int line) { return line + 2 * head_pad(line); }

int head_outer(int line) { return head_height(line) + 2 * HEAD_BORDER; }

int head_space(int line) { return HEAD_TOP + head_outer(line); }

void head_place(struct grid_pos p, char out[HEAD_TEXT]) {
	snprintf(out, HEAD_TEXT, "P%d", p.d);
}

void head_clock(const struct tm *tm, char out[HEAD_TEXT]) {
	if (!strftime(out, HEAD_TEXT, "%Y-%m-%d  %H:%M", tm))
		out[0] = '\0';
}

size_t head_date_len(const char *clock) {
	const char *sep = strstr(clock, "  ");
	return sep ? (size_t)(sep - clock) : 0;
}

const char *head_time(const char *clock) {
	const char *sep = strstr(clock, "  ");
	return sep ? sep + 2 : clock;
}

time_t head_next_minute(time_t now) { return (now / 60 + 1) * 60; }

void head_layout(int w, int line, const struct head_widths *in,
                 struct head_layout *l) {
	int margin = line / 2, b = HEAD_BORDER, inner = head_height(line);
	int clock_w = in->date + in->gap + in->time;

	l->y = in->ink_h > 0 ? b + (inner - in->ink_h) / 2 - in->ink_top
	                     : b + head_pad(line);
	l->place_x = b + margin;
	l->cell = in->cell;
	l->cell_gap = in->cell_gap;
	l->cell_x = l->place_x + in->place + in->cell_after;
	l->cell_y = b + (inner - l->cell) / 2;
	int left_end = in->cell ? l->cell_x + HEAD_CELLS * l->cell +
	                              (HEAD_CELLS - 1) * l->cell_gap + margin
	                        : l->place_x + in->place + margin;
	l->date_x = (w - clock_w) / 2;
	if (l->date_x < left_end)
		l->date_x = left_end;
	l->time_x = l->date_x + in->date + in->gap;
	l->clock_end = l->time_x + in->time;
	int x = w - b - margin;
	for (int i = in->n - 1; i >= 0; i--) {
		l->icon_x[i] = x - in->icon[i];
		l->num_x[i] = l->icon_x[i] - line / 4 - in->num;
		x = l->num_x[i] - line;
	}
	l->net_x = x - in->net;
	l->num_w = in->num;
}

int head_fit(int line, int side) {
	int k = line / HEAD_ROWS > 0 ? line / HEAD_ROWS : 1;
	int inner = head_height(line);
	if (side > 0 && side * k > inner)
		k = inner / side > 0 ? inner / side : 1;
	return k;
}

int head_between(int left, int right, int w) {
	return right - left < w ? -1 : left + (right - left - w) / 2;
}

void head_num_init(struct head_num *n) {
	memset(n, 0, sizeof(*n));
	anim_set(&n->slide, 0);
}

static void aim(struct head_num *n, uint64_t now) {
	int want = n->known && (n->sticky || now < n->until);
	anim_to(&n->slide, want ? 1 : 0, now, HEAD_SLIDE_MS);
}

void head_num_feed(struct head_num *n, int value, int sticky, uint64_t now) {
	if (value < 0) {
		n->known = 0;
		n->until = 0;
		anim_set(&n->slide, 0);
		return;
	}
	if (n->known && value != n->value)
		n->until = now + HEAD_HOLD_MS;
	n->known = 1;
	n->value = value;
	n->sticky = sticky;
	aim(n, now);
}

int head_num_wake(struct head_num *n, uint64_t now) {
	aim(n, now);
	if (anim_running(&n->slide, now))
		return HEAD_FRAME_MS;
	if (n->known && !n->sticky && n->until > now)
		return (int)(n->until - now);
	return -1;
}

double head_num_at(const struct head_num *n, uint64_t now) {
	return anim_value(&n->slide, now);
}

int head_battery_sticky(int battery, int charging) {
	return battery >= 0 && (charging || battery <= HEAD_LOW);
}
