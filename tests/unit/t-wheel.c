#include "test.h"
#include "wheel.c"

static struct wheel_conf c;
static char err[WHEEL_ERR_MAX];

static int parse(const char *t) {
	err[0] = '\0';
	return wheel_parse(t, strlen(t), &c, err);
}

int main(void) {
	wheel_default(&c);
	CHECK(c.animate == WHEEL_ACTIVE && c.turn == 35 && c.fps == 15 &&
	          c.idle == 10 && c.focused == 125 && c.unfocused == 55 &&
	          c.battery == 20 && c.ncolors == 4,
	      "the defaults to start the prototype with");
	CHECK(parse("animate = always\nturn = 30\nfps = 20\nidle = 5\n"
	            "colors = focus 4fb3c8\nunfocused = 40\nbattery = 10\n") == 0 &&
	          c.animate == WHEEL_ALWAYS && c.turn == 30 && c.fps == 20 &&
	          c.ncolors == 2 && !strcmp(c.colors[0], "focus"),
	      "every key, colors of the theme or in hex");
	CHECK(parse("fps = 0\n") < 0 && !strcmp(err, "line 1: bad fps") &&
	          parse("animate = sometimes\n") < 0 && parse("turn = 1\n") < 0 &&
	          parse("x {\n}\n") == 0 && parse("colors = a/b\n") < 0,
	      "out of range, unknown and bad names are refused");
	uint32_t stops[2] = {0xff000000u, 0xffffffffu}, lut[WHEEL_LUT];
	wheel_lut(stops, 2, lut);
	CHECK(lut[0] == 0xff000000u && lut[WHEEL_LUT / 2] == 0xffffffffu,
	      "the wheel goes through its colors");
	CHECK(lut[WHEEL_LUT / 4] != lut[0] && lut[WHEEL_LUT - 1] != 0xffffffffu &&
	          (lut[WHEEL_LUT - 1] & 0xff) < 0x10,
	      "blurred between them, and round back to the first");
	CHECK(wheel_mix(0xff000000u, 0xffc8c8c8u, 30) == 0xff3c3c3cu &&
	          wheel_mix(0xff102030u, 0xffffffffu, 100) == 0xffffffffu,
	      "a dimmed border, mixed toward the background");
	CHECK(wheel_mix(0xff000000u, 0xff808080u, 150) == 0xffc0c0c0u &&
	          wheel_mix(0xff000000u, 0xff808080u, 250) == 0xffffffffu,
	      "a focused border brighter than its color, toward white");
	CHECK(wheel_angle(1, 0) == 0 && wheel_angle(0, 1) == WHEEL_LUT / 4 &&
	          wheel_angle(-1, 0) == WHEEL_LUT / 2,
	      "the place of a pixel around the centre");
	wheel_default(&c);
	CHECK(wheel_turning(&c, 0, 80, 0, 3000) &&
	          !wheel_turning(&c, 0, 80, 0, 10000) &&
	          !wheel_turning(&c, 1, 80, 0, 0),
	      "active: while used, still after the idle seconds, never locked");
	CHECK(!wheel_turning(&c, 0, 15, 0, 0) && wheel_turning(&c, 0, 15, 1, 0),
	      "still on a low battery, unless charging");
	c.animate = WHEEL_AC;
	CHECK(!wheel_turning(&c, 0, 80, 0, 0) && wheel_turning(&c, 0, -1, 0, 0) &&
	          wheel_turning(&c, 0, 80, 1, 99999),
	      "ac: on the charger or with no battery");
	c.animate = WHEEL_OFF;
	CHECK(!wheel_turning(&c, 0, -1, 0, 0), "off: never");
	return test_summary();
}
