#ifndef TUNDRA_FLARE_H
#define TUNDRA_FLARE_H

struct server;
struct wlr_output;
struct wlr_surface;

int flare_init(struct server *s);
void flare_finish(struct server *s);
void flare_start(struct server *s);
void flare_attend(struct server *s);
void flare_locked(struct server *s, int locked);
void flare_output_gone(struct server *s, struct wlr_output *o);
struct wlr_surface *flare_keyboard(struct server *s);
int flare_surfaces(struct server *s);
int flare_at(struct server *s, int *right, int *top);
int flare_card_info(struct server *s, int i, int *x, int *y, int *w, int *h,
                    int *intensity, int *dark);

#endif
