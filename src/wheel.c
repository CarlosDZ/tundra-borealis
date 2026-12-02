#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "wheel.h"

static const char *const modes[] = {"off", "active", "always", "ac"};

const char *wheel_mode_name(enum wheel_animate a) { return modes[a]; }

void wheel_default(struct wheel_conf *c) {
	static const char *const def[] = {"f4dcf4", "dcb2ec", "b07fdb", "7a4cb5"};
	memset(c, 0, sizeof(*c));
	c->animate = WHEEL_ACTIVE;
	c->turn = 35;
	c->fps = 15;
	c->idle = 10;
	c->focused = 125;
	c->unfocused = 55;
	c->battery = 20;
	for (int i = 0; i < 4; i++)
		snprintf(c->colors[i], WHEEL_NAME_MAX, "%s", def[i]);
	c->ncolors = 4;
}

static int number(const char *s, int lo, int hi, int *out) {
	char *end;
	long v = strtol(s, &end, 10);
	if (end == s || *end || v < lo || v > hi)
		return -1;
	*out = (int)v;
	return 0;
}

static int name_ok(const char *s) {
	size_t n = strlen(s);
	if (!n || n >= WHEEL_NAME_MAX)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'F') ||
		      (s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == '_' ||
		      s[i] == '-'))
			return 0;
	return 1;
}

static int colors(const char *v, struct wheel_conf *c) {
	char buf[TCONF_VALUE_MAX], *save = NULL;
	snprintf(buf, sizeof(buf), "%s", v);
	c->ncolors = 0;
	for (char *w = strtok_r(buf, " \t", &save); w;
	     w = strtok_r(NULL, " \t", &save)) {
		if (c->ncolors == WHEEL_COLORS || !name_ok(w))
			return -1;
		snprintf(c->colors[c->ncolors++], WHEEL_NAME_MAX, "%s", w);
	}
	return c->ncolors ? 0 : -1;
}

static int item(const struct tconf_item *it, struct wheel_conf *c) {
	const char *k = it->key, *v = it->value;
	if (!strcmp(k, "animate")) {
		for (int i = 0; i < 4; i++)
			if (!strcmp(v, modes[i])) {
				c->animate = (enum wheel_animate)i;
				return 0;
			}
		return -1;
	}
	if (!strcmp(k, "turn"))
		return number(v, 2, 3600, &c->turn);
	if (!strcmp(k, "fps"))
		return number(v, 1, 60, &c->fps);
	if (!strcmp(k, "idle"))
		return number(v, 1, 3600, &c->idle);
	if (!strcmp(k, "focused"))
		return number(v, 0, 200, &c->focused);
	if (!strcmp(k, "unfocused"))
		return number(v, 0, 200, &c->unfocused);
	if (!strcmp(k, "battery"))
		return number(v, 0, 100, &c->battery);
	if (!strcmp(k, "colors"))
		return colors(v, c);
	return -1;
}

int wheel_parse(const char *text, size_t len, struct wheel_conf *c,
                char err[WHEEL_ERR_MAX]) {
	static struct tconf g;
	struct wheel_conf w;
	wheel_default(&w);
	if (tconf_parse(text, len, &g) < 0) {
		snprintf(err, WHEEL_ERR_MAX, "line %d: %.60s", g.err_line, g.err);
		return -1;
	}
	for (int i = 0; i < g.n; i++) {
		const struct tconf_item *it = &g.items[i];
		if (it->block >= 0 || item(it, &w) < 0) {
			snprintf(err, WHEEL_ERR_MAX, "line %d: bad %s", it->line, it->key);
			return -1;
		}
	}
	*c = w;
	return 0;
}

static double lin(uint32_t c, int shift) {
	double v = (double)(c >> shift & 0xff) / 255.0;
	return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
}

static uint32_t enc(double v) {
	v = v <= 0.0031308 ? v * 12.92 : 1.055 * pow(v, 1 / 2.4) - 0.055;
	long r = lround(v * 255);
	return (uint32_t)(r < 0 ? 0 : r > 255 ? 255 : r);
}

void wheel_lut(const uint32_t *stops, int n, uint32_t lut[WHEEL_LUT]) {
	for (int i = 0; i < WHEEL_LUT; i++) {
		if (n <= 0) {
			lut[i] = 0xff000000u;
			continue;
		}
		double pos = (double)i * n / WHEEL_LUT;
		int a = (int)pos % n, b = (a + 1) % n;
		double t = pos - floor(pos);
		t = t * t * (3 - 2 * t);
		uint32_t px = 0xff000000u;
		for (int s = 0; s <= 16; s += 8)
			px |= enc(lin(stops[a], s) * (1 - t) + lin(stops[b], s) * t) << s;
		lut[i] = px;
	}
}

uint32_t wheel_mix(uint32_t under, uint32_t over, int pct) {
	uint32_t px = 0xff000000u;
	if (pct > 100)
		return wheel_mix(over, 0xffffffffu, pct > 200 ? 100 : pct - 100);
	if (pct < 0)
		pct = 0;
	for (int s = 0; s <= 16; s += 8) {
		uint32_t a = under >> s & 0xff, b = over >> s & 0xff;
		px |= ((a * (uint32_t)(100 - pct) + b * (uint32_t)pct + 50) / 100) << s;
	}
	return px;
}

int wheel_angle(double dx, double dy) {
	double a = atan2(dy, dx);
	if (a < 0)
		a += 2 * M_PI;
	int i = (int)(a * WHEEL_LUT / (2 * M_PI));
	return i >= WHEEL_LUT ? WHEEL_LUT - 1 : i;
}

int wheel_turning(const struct wheel_conf *c, int locked, int battery,
                  int charging, uint64_t since_input_ms) {
	int on_battery = battery >= 0 && !charging;
	if (locked || c->animate == WHEEL_OFF)
		return 0;
	if (on_battery && battery < c->battery)
		return 0;
	if (c->animate == WHEEL_AC)
		return !on_battery;
	if (c->animate == WHEEL_ALWAYS)
		return 1;
	return since_input_ms < (uint64_t)c->idle * 1000;
}
