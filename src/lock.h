#ifndef TUNDRA_LOCK_H
#define TUNDRA_LOCK_H

struct server;

int lock_init(struct server *s);
void lock_finish(struct server *s);
int lock_available(void);
#include <stdint.h>

void lock_begin(struct server *s, int cut);
void lock_quit(struct server *s);
int lock_step(struct server *s, uint64_t now);
void lock_curtain(struct server *s, double from, uint64_t start);
uint64_t lock_intro_ms(const struct server *s, int step);
void lock_cover(struct server *s);
void lock_focus(struct server *s);

#endif
