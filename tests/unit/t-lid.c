#include "lid.c"
#include "test.h"

int main(void) {
	CHECK(lid_closed(LID_SUSPEND, 0) == (LID_LOCK | LID_SLEEP) &&
	          lid_closed(LID_SUSPEND, 1) == (LID_LOCK | LID_SLEEP),
	      "closed to suspend: lock, then sleep, with or without a screen");
	CHECK(lid_closed(LID_SCREEN, 1) == LID_INNER_OFF,
	      "closed with a screen beside: only the inner screen goes off");
	CHECK(lid_closed(LID_SCREEN, 0) == (LID_LOCK | LID_INNER_OFF),
	      "and without one, the session locks");
	CHECK(lid_opened() == LID_INNER_ON, "opened, the inner screen comes back");
	CHECK(!strcmp(lid_state(LID_SUSPEND), "suspend") &&
	          !strcmp(lid_state(LID_SCREEN), "screen"),
	      "the states the header draws");
	CHECK(lid_internal("eDP-1") && lid_internal("LVDS-1") &&
	          !lid_internal("HDMI-A-1") && !lid_internal(NULL),
	      "the inner screen by its connector");
	return test_summary();
}
