#ifndef TUNDRA_ROUND_H
#define TUNDRA_ROUND_H

#include <stdint.h>

enum round_corner { ROUND_TL, ROUND_TR, ROUND_BL, ROUND_BR };

#define ROUND_MAX 32

void round_corner(int r, int line_w, uint32_t outside, uint32_t line,
                  enum round_corner corner, uint32_t *px);
void round_coverage(int r, int line_w, enum round_corner corner, uint8_t *n_out,
                    uint8_t *n_in);
uint32_t round_mix(uint32_t outside, uint32_t line, int n_out, int n_in);

#endif
