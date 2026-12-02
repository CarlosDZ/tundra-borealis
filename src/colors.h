#ifndef TUNDRA_COLORS_H
#define TUNDRA_COLORS_H

#include <stdint.h>

struct tdraw_theme;

struct colors {
	uint32_t background, low, surface, text, dim, border, focus, accent, alert,
	    warn, ok, fallen, place;
};

void colors_load(struct colors *c, const struct tdraw_theme *t);

void colors_rgba(uint32_t argb, float out[4]);
uint32_t colors_named(const struct tdraw_theme *t, const char *name,
                      uint32_t fallback);

uint32_t colors_darker(uint32_t argb, int pct);
uint32_t colors_grad(uint32_t top, uint32_t low, int y, int h);
uint32_t colors_background_at(const struct colors *c, int flat, int y, int h);

#endif
