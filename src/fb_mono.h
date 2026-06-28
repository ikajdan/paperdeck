#ifndef FB_MONO_H
#define FB_MONO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct fb_mono {
	uint8_t *data;
	size_t len;
	int width;
	int height;
};

void fb_mono_clear(const struct fb_mono *fb, bool white);
void fb_mono_pixel(const struct fb_mono *fb, int x, int y, bool black);
void fb_mono_fill_rect(const struct fb_mono *fb, int x, int y, int w, int h, bool black);
void fb_mono_draw_bitmap(const struct fb_mono *fb, int x, int y, const uint8_t *data,
			 int width, int height, int stride, bool black);
int fb_mono_text_width(const char *text, int scale);
void fb_mono_draw_text_color(const struct fb_mono *fb, int x, int y, const char *text,
			     int scale, bool black);
void fb_mono_draw_text(const struct fb_mono *fb, int x, int y, const char *text, int scale);

#endif
