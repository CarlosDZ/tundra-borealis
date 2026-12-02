#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/draw.h>

#include "colors.h"

static uint32_t look(const struct tdraw_theme *t, const char *name,
                     uint32_t tundra) {
	char own[48];

	snprintf(own, sizeof(own), "borealis.%s", name);
	return tdraw_theme_color(t, own, tdraw_theme_color(t, name, tundra));
}

void colors_load(struct colors *c, const struct tdraw_theme *t) {
	c->background = look(t, "background", 0xff141a1e);
	c->low = look(t, "background.low", colors_darker(c->background, 70));
	c->surface = look(t, "surface", 0xff1f2529);
	c->text = look(t, "text", 0xffccd2d6);
	c->dim = look(t, "dim", 0xff889196);
	c->border = look(t, "border", 0xff3e494f);
	c->focus = look(t, "focus", 0xff74acfe);
	c->accent = look(t, "accent", 0xff66dc5c);
	c->alert = look(t, "alert", 0xffff1712);
	c->warn = look(t, "warn", 0xffd2a408);
	c->ok = look(t, "ok", 0xff65c55b);
	c->fallen = look(t, "fallen", 0xff4d2623);
	c->place = look(t, "place", 0xffb07fdb);
}

void colors_rgba(uint32_t argb, float out[4]) {
	float a = (float)(argb >> 24) / 255.0f;

	out[0] = (float)(argb >> 16 & 0xff) / 255.0f * a;
	out[1] = (float)(argb >> 8 & 0xff) / 255.0f * a;
	out[2] = (float)(argb & 0xff) / 255.0f * a;
	out[3] = a;
}

uint32_t colors_darker(uint32_t argb, int pct) {
	uint32_t px = argb & 0xff000000u;
	for (int s = 0; s <= 16; s += 8)
		px |= ((argb >> s & 0xff) * (uint32_t)pct + 50) / 100 << s;
	return px;
}

uint32_t colors_grad(uint32_t top, uint32_t low, int y, int h) {
	uint32_t px = 0;
	if (h < 1)
		return top;
	if (y < 0)
		y = 0;
	if (y >= h)
		y = h - 1;
	long num = 2L * y + 1, den = 2L * h;
	for (int s = 0; s <= 24; s += 8) {
		long a = top >> s & 0xff, b = low >> s & 0xff;
		long v = a * den + (b - a) * num;
		px |= (uint32_t)((v + den / 2) / den) << s;
	}
	return px;
}

uint32_t colors_background_at(const struct colors *c, int flat, int y, int h) {
	return flat ? c->background : colors_grad(c->background, c->low, y, h);
}

uint32_t colors_named(const struct tdraw_theme *t, const char *name,
                      uint32_t fallback) {
	size_t n = strlen(name);
	int hex = n == 6;
	for (size_t i = 0; hex && i < n; i++)
		hex = (name[i] >= '0' && name[i] <= '9') ||
		      (name[i] >= 'a' && name[i] <= 'f') ||
		      (name[i] >= 'A' && name[i] <= 'F');
	if (hex)
		return 0xff000000u | (uint32_t)strtoul(name, NULL, 16);
	return look(t, name, fallback);
}
