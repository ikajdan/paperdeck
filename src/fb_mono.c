#include "fb_mono.h"

#include <string.h>

#include <zephyr/sys/util.h>

void fb_mono_clear(const struct fb_mono *fb, bool white)
{
	memset(fb->data, white ? 0xff : 0x00, fb->len);
}

void fb_mono_pixel(const struct fb_mono *fb, int x, int y, bool black)
{
	if (x < 0 || x >= fb->width || y < 0 || y >= fb->height) {
		return;
	}

	uint32_t index = (uint32_t)y * (fb->width / 8) + (uint32_t)x / 8;
	uint8_t mask = BIT(7 - (x % 8));

	if (black) {
		fb->data[index] &= ~mask;
	} else {
		fb->data[index] |= mask;
	}
}

void fb_mono_fill_rect(const struct fb_mono *fb, int x, int y, int w, int h, bool black)
{
	for (int yy = y; yy < y + h; yy++) {
		for (int xx = x; xx < x + w; xx++) {
			fb_mono_pixel(fb, xx, yy, black);
		}
	}
}

static uint8_t glyph_col(char c, int col)
{
	switch (c) {
	case 'A': { const uint8_t g[] = {0x7e, 0x11, 0x11, 0x11, 0x7e}; return g[col]; }
	case 'E': { const uint8_t g[] = {0x7f, 0x49, 0x49, 0x49, 0x41}; return g[col]; }
	case 'H': { const uint8_t g[] = {0x7f, 0x08, 0x08, 0x08, 0x7f}; return g[col]; }
	case 'L': { const uint8_t g[] = {0x7f, 0x40, 0x40, 0x40, 0x40}; return g[col]; }
	case 'O': { const uint8_t g[] = {0x3e, 0x41, 0x41, 0x41, 0x3e}; return g[col]; }
	case 'P': { const uint8_t g[] = {0x7f, 0x09, 0x09, 0x09, 0x06}; return g[col]; }
	case 'R': { const uint8_t g[] = {0x7f, 0x09, 0x19, 0x29, 0x46}; return g[col]; }
	case 'Y': { const uint8_t g[] = {0x07, 0x08, 0x70, 0x08, 0x07}; return g[col]; }
	case 'Z': { const uint8_t g[] = {0x61, 0x51, 0x49, 0x45, 0x43}; return g[col]; }
	case ',': { const uint8_t g[] = {0x00, 0x80, 0x60, 0x00, 0x00}; return g[col]; }
	case '!': { const uint8_t g[] = {0x00, 0x00, 0x5f, 0x00, 0x00}; return g[col]; }
	default:
		return 0x00;
	}
}

static void draw_char(const struct fb_mono *fb, int x, int y, char c, int scale)
{
	for (int col = 0; col < 5; col++) {
		uint8_t bits = glyph_col(c, col);

		for (int row = 0; row < 8; row++) {
			if ((bits & BIT(row)) != 0) {
				fb_mono_fill_rect(fb, x + col * scale, y + row * scale,
						  scale, scale, true);
			}
		}
	}
}

void fb_mono_draw_text(const struct fb_mono *fb, int x, int y, const char *text, int scale)
{
	while (*text != '\0') {
		if (*text != ' ') {
			draw_char(fb, x, y, *text, scale);
		}
		x += 6 * scale;
		text++;
	}
}
