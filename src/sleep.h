#ifndef TUNDRA_SLEEP_H
#define TUNDRA_SLEEP_H

struct server;

int sleep_init(struct server *s);
void sleep_finish(struct server *s);
void sleep_lid(struct server *s, int closed);
void sleep_toggle(struct server *s);
void sleep_prepare(struct server *s, int going);
void sleep_locked(struct server *s);

#endif
