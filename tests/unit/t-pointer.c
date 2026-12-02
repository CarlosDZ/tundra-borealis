#include "pointer.c"
#include "test.h"

#include <string.h>

int main(void) {
	struct pointer_conf c;
	struct pointer_shapes p;
	char err[POINTER_ERR_MAX];
	static const char shapes[] =
	    "grid = 32\n"
	    "arrow {\n\thot = 4 2\n\tpoly = 4 2  4 25  21 18.6\n}\n"
	    "text {\n\thot = 16 16\n\tpoly = 11 3  21 3  21 29\n}\n"
	    "hand {\n\thot = 13 3\n\tpoly = 1 1  2 2  3 1\n\tpoly = 5 5  6 6  7 "
	    "5\n}\n"
	    "wait {\n\thot = 16 16\n\tpoly = 8 3  24 3  16 16\n}\n";

	CHECK(pointer_of("text") == POINTER_TEXT &&
	          pointer_of("vertical-text") == POINTER_TEXT &&
	          pointer_of("pointer") == POINTER_HAND &&
	          pointer_of("progress") == POINTER_WAIT &&
	          pointer_of("default") == POINTER_ARROW &&
	          pointer_of("ew-resize") == POINTER_ARROW && pointer_of(NULL) == 0,
	      "the shapes programs ask for by name, the arrow for the rest");
	CHECK(pointer_size(1080) == 24 && pointer_size(2160) == 48 &&
	          pointer_size(600) == 16,
	      "a 45th of the screen's height, 16 at least");

	pointer_conf_default(&c);
	CHECK(!c.png && !strcmp(c.fill, "cursor") &&
	          !strcmp(c.outline, "cursor.outline"),
	      "by default, vector, in the colors cursor and cursor.outline");
	const char *colors = "fill = accent\noutline = 000000\n";
	CHECK(pointer_conf_parse(colors, strlen(colors), &c, err) == 0 &&
	          !strcmp(c.fill, "accent") && !strcmp(c.outline, "000000"),
	      "the colors, a name of the theme or an RGB");
	const char *png = "style = png\ndir = /home/x/cur\narrow = 3 2\n";
	CHECK(pointer_conf_parse(png, strlen(png), &c, err) == 0 && c.png &&
	          !strcmp(c.dir, "/home/x/cur") && c.hot[POINTER_ARROW][0] == 3 &&
	          c.hot[POINTER_ARROW][1] == 2,
	      "or a PNG of its own per shape, with its hot point");
	CHECK(pointer_conf_parse("style = png\n", 12, &c, err) < 0 &&
	          pointer_conf_parse("dir = here\n", 11, &c, err) < 0 &&
	          pointer_conf_parse("size = 3\n", 9, &c, err) < 0,
	      "a PNG style without its folder, a relative one or an unknown key "
	      "is refused");

	CHECK(pointer_shapes_parse(shapes, strlen(shapes), &p, err) == 0 &&
	          p.grid == 32 && p.s[POINTER_ARROW].hot[0] == 4 &&
	          p.s[POINTER_ARROW].poly[0].n == 3 &&
	          p.s[POINTER_HAND].npoly == 2 &&
	          p.s[POINTER_ARROW].poly[0].xy[5] > 18.5f,
	      "the shapes file: a grid, and each shape its hot point and polygons");
	const char *lacking =
	    "grid = 32\narrow {\n\thot = 1 1\n\tpoly = 1 1 2 2 3 1\n}\n";
	CHECK(pointer_shapes_parse(lacking, strlen(lacking), &p, err) < 0 &&
	          strstr(err, "text"),
	      "every shape is needed");
	return test_summary();
}
