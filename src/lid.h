#ifndef TUNDRA_LID_H
#define TUNDRA_LID_H

enum lid_mode { LID_SUSPEND, LID_SCREEN };

#define LID_LOCK 1u
#define LID_SLEEP 2u
#define LID_INNER_OFF 4u
#define LID_INNER_ON 8u

unsigned int lid_closed(enum lid_mode mode, int external);
unsigned int lid_opened(void);
const char *lid_state(enum lid_mode mode);
int lid_internal(const char *output);

#endif
