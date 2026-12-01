#ifndef TUNDRA_ROUND_H
#define TUNDRA_ROUND_H

#include <stdint.h>

enum round_corner { ROUND_TL, ROUND_TR, ROUND_BL, ROUND_BR };

void round_corner(int r, int line_w, uint32_t outside, uint32_t line,
                  enum round_corner corner, uint32_t *px);

#endif
