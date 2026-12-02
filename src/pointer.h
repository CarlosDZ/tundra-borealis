#ifndef TUNDRA_POINTER_H
#define TUNDRA_POINTER_H

#include <stddef.h>

#define POINTER_POINTS 32
#define POINTER_POLYS 4
#define POINTER_NAME_MAX 32
#define POINTER_PATH_MAX 256
#define POINTER_ERR_MAX 96

enum pointer_shape {
	POINTER_ARROW,
	POINTER_TEXT,
	POINTER_HAND,
	POINTER_WAIT,
	POINTER_SHAPES
};

struct pointer_poly {
	int n;
	float xy[2 * POINTER_POINTS];
};

struct pointer_shapes {
	int grid;
	struct {
		int hot[2], npoly;
		struct pointer_poly poly[POINTER_POLYS];
	} s[POINTER_SHAPES];
};

struct pointer_conf {
	int png;
	char fill[POINTER_NAME_MAX], outline[POINTER_NAME_MAX];
	char dir[POINTER_PATH_MAX];
	int hot[POINTER_SHAPES][2];
};

const char *pointer_name(enum pointer_shape s);
enum pointer_shape pointer_of(const char *wanted);
int pointer_size(int screen_h);

void pointer_conf_default(struct pointer_conf *c);
int pointer_conf_parse(const char *text, size_t len, struct pointer_conf *c,
                       char err[POINTER_ERR_MAX]);
int pointer_shapes_parse(const char *text, size_t len, struct pointer_shapes *p,
                         char err[POINTER_ERR_MAX]);

#endif
