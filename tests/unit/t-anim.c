#include "anim.c"
#include "test.h"

int main(void) {
	struct anim a;
	anim_set(&a, 30);
	CHECK(anim_value(&a, 0) == 30 && !anim_running(&a, 0), "a still value");
	anim_to(&a, 100, 1000, 105);
	CHECK(anim_value(&a, 1000) == 30 && anim_running(&a, 1000),
	      "starts from where it was");
	double mid = anim_value(&a, 1052);
	CHECK(mid > 65 && mid < 100, "eases out: past half by half the time");
	CHECK(anim_value(&a, 1105) == 100 && !anim_running(&a, 1105),
	      "and arrives on time");
	anim_to(&a, 30, 2000, 105);
	anim_to(&a, 100, 2030, 105);
	double back = anim_value(&a, 2030);
	CHECK(
	    back < 100 && back > 30 && anim_value(&a, 2135) == 100,
	    "turned back halfway, it goes from where it is, with no jump or wait");
	anim_to(&a, 30, 3000, 105);
	double first = anim_value(&a, 3050);
	anim_to(&a, 30, 3050, 105);
	CHECK(anim_value(&a, 3050) == first && anim_value(&a, 3105) == 30,
	      "asked again for the same end, it keeps its course");
	CHECK(anim_ease_out(0) == 0 && anim_ease_out(1) == 1 &&
	          anim_ease_out(2) == 1,
	      "the curve");
	return test_summary();
}
