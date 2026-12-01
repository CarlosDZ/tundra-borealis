#include "round.h"

#define ROUND_SS 8

static uint32_t channel(uint32_t argb, int shift) {
	uint32_t a = argb >> 24, c = shift == 24 ? 255 : argb >> shift & 0xff;
	return (c * a + 127) / 255;
}

static uint32_t mix(uint32_t outside, uint32_t line, int n_out, int n_in) {
	const int all = ROUND_SS * ROUND_SS;
	uint32_t px = 0;
	for (int shift = 0; shift <= 24; shift += 8) {
		uint32_t v = channel(outside, shift) * (uint32_t)(all - n_out) +
		             channel(line, shift) * (uint32_t)(n_out - n_in);
		px |= (v + all / 2) / all << shift;
	}
	return px;
}

void round_corner(int r, int line_w, uint32_t outside, uint32_t line,
                  enum round_corner corner, uint32_t *px) {
	long outer = (long)r * r * ROUND_SS * ROUND_SS * 4;
	long in_r = r - line_w > 0 ? r - line_w : 0;
	long inner = in_r * in_r * ROUND_SS * ROUND_SS * 4;
	for (int j = 0; j < r; j++) {
		for (int i = 0; i < r; i++) {
			int n_out = 0, n_in = 0;
			for (int b = 0; b < ROUND_SS; b++) {
				for (int a = 0; a < ROUND_SS; a++) {
					long dx = (long)(r - i) * ROUND_SS * 2 - (2 * a + 1);
					long dy = (long)(r - j) * ROUND_SS * 2 - (2 * b + 1);
					long d = dx * dx + dy * dy;
					n_out += d <= outer;
					n_in += d < inner;
				}
			}
			int x = corner == ROUND_TR || corner == ROUND_BR ? r - 1 - i : i;
			int y = corner == ROUND_BL || corner == ROUND_BR ? r - 1 - j : j;
			px[y * r + x] = mix(outside, line, n_out, n_in);
		}
	}
}
