#ifndef TUNDRA_RING_H
#define TUNDRA_RING_H

#include <stdint.h>

struct server;
struct ring;
struct wlr_scene_tree;

int rings_init(struct server *s);
void rings_finish(struct server *s);
void rings_input(struct server *s);
void rings_theme(struct server *s);

struct ring *ring_new(struct server *s, struct wlr_scene_tree *tree);
void ring_free(struct ring *r);
void ring_place(struct server *s, struct ring *r, int focused, int x, int y,
                int ow, int oh, int radius, int index);
void ring_put(struct server *s, struct ring *r, int focused, int x, int y,
              int ow, int oh, int radius, int cx, int cy);
void ring_hide(struct ring *r);
void ring_opacity(struct ring *r, float a);
void ring_clear(struct ring *r, int clear);
void ring_dark(struct server *s, struct ring *r, int dark);

int ring_shown(const struct ring *r);
int ring_is_dark(const struct ring *r);
int ring_intensity(const struct ring *r, uint64_t now);
uint32_t ring_pixel(const struct ring *r, int part, int x, int y);
void ring_part_box(const struct ring *r, int part, int *x, int *y, int *w,
                   int *h);

#endif
