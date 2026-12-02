#ifndef TUNDRA_WHEEL_H
#define TUNDRA_WHEEL_H

#include <stddef.h>
#include <stdint.h>

#define WHEEL_LUT 1024
#define WHEEL_COLORS 8
#define WHEEL_NAME_MAX 32
#define WHEEL_ERR_MAX 96

enum wheel_animate { WHEEL_OFF, WHEEL_ACTIVE, WHEEL_ALWAYS, WHEEL_AC };

struct wheel_conf {
	enum wheel_animate animate;
	int turn, fps, idle, focused, unfocused, battery;
	char colors[WHEEL_COLORS][WHEEL_NAME_MAX];
	int ncolors;
};

void wheel_default(struct wheel_conf *c);
int wheel_parse(const char *text, size_t len, struct wheel_conf *c,
                char err[WHEEL_ERR_MAX]);
void wheel_lut(const uint32_t *stops, int n, uint32_t lut[WHEEL_LUT]);
uint32_t wheel_mix(uint32_t under, uint32_t over, int pct);
int wheel_angle(double dx, double dy);
int wheel_turning(const struct wheel_conf *c, int locked, int battery,
                  int charging, uint64_t since_input_ms);
const char *wheel_mode_name(enum wheel_animate a);

#endif
