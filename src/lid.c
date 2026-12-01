#include <string.h>

#include "lid.h"

unsigned int lid_closed(enum lid_mode mode, int external) {
	if (mode == LID_SUSPEND)
		return LID_LOCK | LID_SLEEP;
	return external ? LID_INNER_OFF : LID_LOCK | LID_INNER_OFF;
}

unsigned int lid_opened(void) { return LID_INNER_ON; }

const char *lid_state(enum lid_mode mode) {
	return mode == LID_SUSPEND ? "suspend" : "screen";
}

int lid_internal(const char *output) {
	return output &&
	       (!strncmp(output, "eDP", 3) || !strncmp(output, "LVDS", 4) ||
	        !strncmp(output, "DSI", 3));
}
