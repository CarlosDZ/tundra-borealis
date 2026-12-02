#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "pointer.h"

static const char *const names[POINTER_SHAPES] = {"arrow", "text", "hand",
                                                  "wait"};

const char *pointer_name(enum pointer_shape s) {
	return s >= 0 && s < POINTER_SHAPES ? names[s] : "arrow";
}

enum pointer_shape pointer_of(const char *wanted) {
	static const struct {
		const char *name;
		enum pointer_shape s;
	} map[] = {
	    {"text", POINTER_TEXT},     {"vertical-text", POINTER_TEXT},
	    {"pointer", POINTER_HAND},  {"grab", POINTER_HAND},
	    {"grabbing", POINTER_HAND}, {"wait", POINTER_WAIT},
	    {"progress", POINTER_WAIT},
	};
	for (size_t i = 0; wanted && i < sizeof(map) / sizeof(*map); i++)
		if (!strcmp(wanted, map[i].name))
			return map[i].s;
	return POINTER_ARROW;
}

int pointer_size(int screen_h) {
	int size = screen_h / 45;
	return size < 16 ? 16 : size > 256 ? 256 : size;
}

void pointer_conf_default(struct pointer_conf *c) {
	memset(c, 0, sizeof(*c));
	snprintf(c->fill, sizeof(c->fill), "cursor");
	snprintf(c->outline, sizeof(c->outline), "cursor.outline");
}

static int ints(const char *v, int *out, int max) {
	int n = 0;
	char *end;
	while (*v) {
		while (*v == ' ' || *v == '\t')
			v++;
		if (!*v)
			break;
		if (n == max)
			return -1;
		long x = strtol(v, &end, 10);
		if (end == v || x < 0 || x > 4096)
			return -1;
		out[n++] = (int)x;
		v = end;
	}
	return n;
}

static int floats(const char *v, float *out, int max) {
	int n = 0;
	char *end;
	while (*v) {
		while (*v == ' ' || *v == '\t')
			v++;
		if (!*v)
			break;
		if (n == max)
			return -1;
		float x = strtof(v, &end);
		if (end == v || x < -1024 || x > 1024)
			return -1;
		out[n++] = x;
		v = end;
	}
	return n;
}

static int shape_named(const char *name) {
	for (int i = 0; i < POINTER_SHAPES; i++)
		if (!strcmp(name, names[i]))
			return i;
	return -1;
}

static int color_word(const char *v) {
	size_t n = strlen(v);
	if (!n || n >= POINTER_NAME_MAX)
		return 0;
	for (size_t i = 0; i < n; i++)
		if (!(v[i] >= 'a' && v[i] <= 'z') && !(v[i] >= 'A' && v[i] <= 'Z') &&
		    !(v[i] >= '0' && v[i] <= '9') && v[i] != '.')
			return 0;
	return 1;
}

static int conf_item(const struct tconf_item *it, struct pointer_conf *c) {
	int k;
	if (!strcmp(it->key, "style")) {
		if (!strcmp(it->value, "vector"))
			c->png = 0;
		else if (!strcmp(it->value, "png"))
			c->png = 1;
		else
			return -1;
		return 0;
	}
	if (!strcmp(it->key, "fill") || !strcmp(it->key, "outline")) {
		if (!color_word(it->value))
			return -1;
		snprintf(!strcmp(it->key, "fill") ? c->fill : c->outline,
		         POINTER_NAME_MAX, "%s", it->value);
		return 0;
	}
	if (!strcmp(it->key, "dir")) {
		if (it->value[0] != '/' || it->len >= POINTER_PATH_MAX)
			return -1;
		snprintf(c->dir, sizeof(c->dir), "%s", it->value);
		return 0;
	}
	if ((k = shape_named(it->key)) >= 0)
		return ints(it->value, c->hot[k], 2) == 2 ? 0 : -1;
	return -1;
}

int pointer_conf_parse(const char *text, size_t len, struct pointer_conf *c,
                       char err[POINTER_ERR_MAX]) {
	static struct tconf g;
	struct pointer_conf w;
	pointer_conf_default(&w);
	if (tconf_parse(text, len, &g) < 0) {
		snprintf(err, POINTER_ERR_MAX, "line %d: %.60s", g.err_line, g.err);
		return -1;
	}
	for (int i = 0; i < g.n; i++) {
		const struct tconf_item *it = &g.items[i];
		if (it->block >= 0 || conf_item(it, &w) < 0) {
			snprintf(err, POINTER_ERR_MAX, "line %d: bad %s", it->line,
			         it->key);
			return -1;
		}
	}
	if (w.png && !w.dir[0]) {
		snprintf(err, POINTER_ERR_MAX, "style png without dir");
		return -1;
	}
	*c = w;
	return 0;
}

int pointer_shapes_parse(const char *text, size_t len, struct pointer_shapes *p,
                         char err[POINTER_ERR_MAX]) {
	static struct tconf g;
	struct pointer_shapes w;
	int seen[POINTER_SHAPES] = {0};
	memset(&w, 0, sizeof(w));
	if (tconf_parse(text, len, &g) < 0) {
		snprintf(err, POINTER_ERR_MAX, "line %d: %.60s", g.err_line, g.err);
		return -1;
	}
	for (int i = 0; i < g.n; i++) {
		const struct tconf_item *it = &g.items[i];
		int k = it->block >= 0 ? shape_named(g.blocks[it->block].name) : -1;
		int ok = 0;
		if (it->block < 0 && !strcmp(it->key, "grid")) {
			ok = ints(it->value, &w.grid, 1) == 1 && w.grid > 0;
		} else if (k >= 0 && !strcmp(it->key, "hot")) {
			ok = ints(it->value, w.s[k].hot, 2) == 2;
			seen[k] |= 1;
		} else if (k >= 0 && !strcmp(it->key, "poly") &&
		           w.s[k].npoly < POINTER_POLYS) {
			struct pointer_poly *q = &w.s[k].poly[w.s[k].npoly];
			int n = floats(it->value, q->xy, 2 * POINTER_POINTS);
			ok = n >= 6 && n % 2 == 0;
			q->n = n / 2;
			w.s[k].npoly++;
			seen[k] |= 2;
		}
		if (!ok) {
			snprintf(err, POINTER_ERR_MAX, "line %d: bad %s", it->line,
			         it->key);
			return -1;
		}
	}
	if (!w.grid) {
		snprintf(err, POINTER_ERR_MAX, "no grid");
		return -1;
	}
	for (int k = 0; k < POINTER_SHAPES; k++)
		if (seen[k] != 3) {
			snprintf(err, POINTER_ERR_MAX, "%s needs hot and a poly", names[k]);
			return -1;
		}
	*p = w;
	return 0;
}
