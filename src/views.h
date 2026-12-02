#ifndef TUNDRA_VIEWS_H
#define TUNDRA_VIEWS_H

#include "grid.h"

struct server;

#include <stdint.h>

int views_init(struct server *s);
uint64_t views_now(void);
void views_kick(struct server *s);
void views_finish(struct server *s);
void views_apply(struct server *s);
void views_bounce(struct server *s, enum grid_dir dir);
int views_home(struct server *s);
void views_resume(struct server *s);
void views_drag(struct server *s, double dx, double dy);
void views_release(struct server *s);
int views_set(struct server *s, int key, int out[2]);

#endif
