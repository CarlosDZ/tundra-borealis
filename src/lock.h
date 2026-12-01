#ifndef TUNDRA_LOCK_H
#define TUNDRA_LOCK_H

struct server;

int lock_init(struct server *s);
void lock_finish(struct server *s);
int lock_available(void);
void lock_start(struct server *s);
void lock_cover(struct server *s);
void lock_focus(struct server *s);

#endif
