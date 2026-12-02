#include "round.h"

#define ROUND_SS 8

static void n_out_px(uint8_t *n_out, uint8_t *n_in, int at, int o, int i) {
	n_out[at] = (uint8_t)o;
	n_in[at] = (uint8_t)i;
}

static uint32_t channel(uint32_t argb, int shift) {
	uint32_t a = argb >> 24, c = shift == 24 ? 255 : argb >> shift & 0xff;
	return (c * a + 127) / 255;
}

uint32_t round_mix(uint32_t outside, uint32_t line, int n_out, int n_in) {
	const int all = ROUND_SS * ROUND_SS;
	uint32_t px = 0;
	for (int shift = 0; shift <= 24; shift += 8) {
		uint32_t v = channel(outside, shift) * (uint32_t)(all - n_out) +
		             channel(line, shift) * (uint32_t)(n_out - n_in);
		px |= (v + all / 2) / all << shift;
	}
	return px;
}

void round_coverage(int r, int line_w, enum round_corner corner, uint8_t *n_out,
                    uint8_t *n_in) {
	long outer = (long)r * r * ROUND_SS * ROUND_SS * 4;
	long in_r = r - line_w > 0 ? r - line_w : 0;
	long inner = in_r * in_r * ROUND_SS * ROUND_SS * 4;
	for (int j = 0; j < r; j++) {
		for (int i = 0; i < r; i++) {
			int n_o = 0, n_i = 0;
			for (int b = 0; b < ROUND_SS; b++) {
				for (int a = 0; a < ROUND_SS; a++) {
					long dx = (long)(r - i) * ROUND_SS * 2 - (2 * a + 1);
					long dy = (long)(r - j) * ROUND_SS * 2 - (2 * b + 1);
					long d = dx * dx + dy * dy;
					n_o += d <= outer;
					n_i += d < inner;
				}
			}
			int x = corner == ROUND_TR || corner == ROUND_BR ? r - 1 - i : i;
			int y = corner == ROUND_BL || corner == ROUND_BR ? r - 1 - j : j;
			n_out_px(n_out, n_in, y * r + x, n_o, n_i);
		}
	}
}

void round_corner(int r, int line_w, uint32_t outside, uint32_t line,
                  enum round_corner corner, uint32_t *px) {
	uint8_t o[ROUND_MAX * ROUND_MAX], in[ROUND_MAX * ROUND_MAX];
	if (r > ROUND_MAX)
		return;
	round_coverage(r, line_w, corner, o, in);
	for (int i = 0; i < r * r; i++)
		px[i] = round_mix(outside, line, o[i], in[i]);
}
