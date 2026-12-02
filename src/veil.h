#ifndef TUNDRA_VEIL_H
#define TUNDRA_VEIL_H

#include <stdint.h>

struct server;
struct veil;
struct window;
struct wlr_scene_tree;

struct veil *veil_new(struct server *s, struct wlr_scene_tree *parent, int ow,
                      int oh, int y0, int sh, int closing, uint64_t now);
void veil_size(struct veil *v, int ow, int oh, int y0, int sh);
void veil_free(struct veil *v, int scene_gone);
double veil_cover(const struct veil *v, uint64_t now);

void veils_open(struct server *s, struct window *w);
void veils_restart(struct server *s, struct window *w);
void veils_close(struct server *s, struct window *w);
void veils_resize(struct server *s, struct window *w);
int veils_step(struct server *s, uint64_t now);
void veils_finish(struct server *s);
int veils_ghosts(struct server *s);

#endif
