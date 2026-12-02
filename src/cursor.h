#ifndef TUNDRA_CURSOR_H
#define TUNDRA_CURSOR_H

#include "pointer.h"

#define CURSOR_FILL 0xff000000u
#define CURSOR_LINE 0xffffffffu

struct server;

int cursor_init(struct server *s);
void cursor_finish(struct server *s);
void cursor_reload(struct server *s);
void cursor_show(struct server *s, enum pointer_shape shape);
void cursor_moved(struct server *s);

#endif
