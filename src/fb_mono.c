#include "fb_mono.h"

#include <stdlib.h>
#include <string.h>

#include <zephyr/sys/util.h>

typedef struct {
	uint32_t bitmapOffset;
	uint8_t width;
	uint8_t height;
	uint8_t xAdvance;
	int8_t xOffset;
	int8_t yOffset;
} GFXglyph;

typedef struct {
	uint8_t *bitmap;
	GFXglyph *glyph;
	uint16_t first;
	uint16_t last;
	uint8_t yAdvance;
} GFXfont;

#define PROGMEM
#include "../fonts/ModeNine9pt7b.h"
#include "../fonts/ModeNine12pt7b.h"
#include "../fonts/ModeNine18pt7b.h"
#include "../fonts/ModeNine24pt7b.h"
#undef PROGMEM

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

void fb_mono_draw_bitmap(const struct fb_mono *fb, int x, int y, const uint8_t *data,
			 int width, int height, int stride, bool black)
{
	for (int yy = 0; yy < height; yy++) {
		for (int xx = 0; xx < width; xx++) {
			uint8_t byte = data[yy * stride + xx / 8];
			uint8_t mask = BIT(7 - (xx % 8));

			if ((byte & mask) != 0U) {
				fb_mono_pixel(fb, x + xx, y + yy, black);
			}
		}
	}
}

static void draw_thick_line(const struct fb_mono *fb, int x0, int y0, int x1, int y1,
			    int thickness, bool black)
{
	int dx = abs(x1 - x0);
	int sx = x0 < x1 ? 1 : -1;
	int dy = -abs(y1 - y0);
	int sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	int radius = thickness / 2;

	while (true) {
		fb_mono_fill_rect(fb, x0 - radius, y0 - radius, thickness, thickness, black);

		if (x0 == x1 && y0 == y1) {
			break;
		}

		int e2 = 2 * err;

		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

static const GFXfont *font_for_scale(int scale)
{
	if (scale >= 7) {
		return &ModeNine24pt7b;
	}
	if (scale >= 5) {
		return &ModeNine18pt7b;
	}
	if (scale >= 2) {
		return &ModeNine12pt7b;
	}

	return &ModeNine9pt7b;
}

static uint8_t font_ascent(const GFXfont *font)
{
	uint8_t ascent = 0U;

	for (uint16_t c = font->first; c <= font->last; c++) {
		const GFXglyph *glyph = &font->glyph[c - font->first];
		int top = -glyph->yOffset;

		if (top > ascent) {
			ascent = top;
		}
	}

	return ascent;
}

static const GFXglyph *glyph_for_char(const GFXfont *font, char c)
{
	if ((uint8_t)c < font->first || (uint8_t)c > font->last) {
		return NULL;
	}

	return &font->glyph[(uint8_t)c - font->first];
}

static int glyph_advance(const GFXglyph *glyph, char c)
{
	if (glyph == NULL) {
		return 0;
	}

	if (c == ' ') {
		return MAX(1, (int)glyph->xAdvance / 2);
	}

	return glyph->xAdvance;
}

static bool font_needs_synthetic_bold(const GFXfont *font)
{
	return font == &ModeNine9pt7b || font == &ModeNine12pt7b;
}

static bool font_needs_bold_r_leg(const GFXfont *font)
{
	return font == &ModeNine18pt7b || font == &ModeNine24pt7b;
}

static void draw_gfx_char(const struct fb_mono *fb, const GFXfont *font,
			  int x, int baseline_y, char c, bool black)
{
	const GFXglyph *glyph = glyph_for_char(font, c);

	if (glyph == NULL) {
		return;
	}

	uint16_t bit_index = 0U;

	for (uint8_t yy = 0U; yy < glyph->height; yy++) {
		for (uint8_t xx = 0U; xx < glyph->width; xx++) {
			uint8_t byte = font->bitmap[glyph->bitmapOffset + bit_index / 8U];
			uint8_t mask = BIT(7U - bit_index % 8U);

			if ((byte & mask) != 0U) {
				fb_mono_pixel(fb, x + glyph->xOffset + xx,
					      baseline_y + glyph->yOffset + yy, black);
			}
			bit_index++;
		}
	}

}

static void draw_plain_r(const struct fb_mono *fb, const GFXfont *font,
			 int x, int baseline_y, bool black)
{
	const GFXglyph *p_glyph = glyph_for_char(font, 'P');
	const GFXglyph *r_glyph = glyph_for_char(font, 'R');
	int thickness;
	int start_x;
	int start_y;
	int end_x;
	int end_y;

	if (p_glyph == NULL || r_glyph == NULL) {
		draw_gfx_char(fb, font, x, baseline_y, 'R', black);
		return;
	}

	draw_gfx_char(fb, font, x, baseline_y, 'P', black);

	thickness = MAX(2, r_glyph->width / 7);
	start_x = x + p_glyph->xOffset + p_glyph->width * 11 / 20;
	start_y = baseline_y + p_glyph->yOffset + p_glyph->height * 11 / 20;
	end_x = x + r_glyph->xOffset + r_glyph->width - thickness;
	end_y = baseline_y + r_glyph->yOffset + r_glyph->height - 1;

	draw_thick_line(fb, start_x, start_y, end_x, end_y,
			thickness + (font_needs_bold_r_leg(font) ? 1 : 0), black);
}

enum polish_mark {
	POLISH_MARK_ACUTE,
	POLISH_MARK_DOT,
	POLISH_MARK_OGONEK,
	POLISH_MARK_STROKE,
};

static bool polish_glyph_from_utf8(const unsigned char *s, size_t *used,
				   char *base, enum polish_mark *mark)
{
	if (s[0] == 0xc3U && s[1] == 0x93U) {
		*used = 2U;
		*base = 'O';
		*mark = POLISH_MARK_ACUTE;
		return true;
	}
	if (s[0] == 0xc3U && s[1] == 0xb3U) {
		*used = 2U;
		*base = 'o';
		*mark = POLISH_MARK_ACUTE;
		return true;
	}
	if (s[0] == 0xc4U) {
		*used = 2U;
		switch (s[1]) {
		case 0x84:
			*base = 'A';
			*mark = POLISH_MARK_OGONEK;
			return true;
		case 0x85:
			*base = 'a';
			*mark = POLISH_MARK_OGONEK;
			return true;
		case 0x86:
			*base = 'C';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0x87:
			*base = 'c';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0x98:
			*base = 'E';
			*mark = POLISH_MARK_OGONEK;
			return true;
		case 0x99:
			*base = 'e';
			*mark = POLISH_MARK_OGONEK;
			return true;
		default:
			break;
		}
	}
	if (s[0] == 0xc5U) {
		*used = 2U;
		switch (s[1]) {
		case 0x81:
			*base = 'L';
			*mark = POLISH_MARK_STROKE;
			return true;
		case 0x82:
			*base = 'l';
			*mark = POLISH_MARK_STROKE;
			return true;
		case 0x83:
			*base = 'N';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0x84:
			*base = 'n';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0x9a:
			*base = 'S';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0x9b:
			*base = 's';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0xb9:
			*base = 'Z';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0xba:
			*base = 'z';
			*mark = POLISH_MARK_ACUTE;
			return true;
		case 0xbb:
			*base = 'Z';
			*mark = POLISH_MARK_DOT;
			return true;
		case 0xbc:
			*base = 'z';
			*mark = POLISH_MARK_DOT;
			return true;
		default:
			break;
		}
	}

	return false;
}

static int draw_polish_char(const struct fb_mono *fb, const GFXfont *font,
			    int x, int baseline_y, char base,
			    enum polish_mark mark, bool black)
{
	const GFXglyph *glyph = glyph_for_char(font, base);
	int thickness;
	int left;
	int right;
	int top;
	int bottom;
	int mid_y;

	if (glyph == NULL) {
		return 0;
	}

	draw_gfx_char(fb, font, x, baseline_y, base, black);

	thickness = MAX(1, glyph->width / 12);
	left = x + glyph->xOffset;
	right = left + glyph->width - 1;
	top = baseline_y + glyph->yOffset;
	bottom = top + glyph->height - 1;

	switch (mark) {
	case POLISH_MARK_ACUTE:
		draw_thick_line(fb, left + glyph->width * 3 / 5, top - 2,
				left + glyph->width * 4 / 5, top - MAX(5, glyph->height / 5),
				thickness, black);
		break;
	case POLISH_MARK_DOT:
		fb_mono_fill_rect(fb, left + glyph->width / 2, top - MAX(5, glyph->height / 5),
				  MAX(2, thickness + 1), MAX(2, thickness + 1), black);
		break;
	case POLISH_MARK_OGONEK:
		draw_thick_line(fb, right - glyph->width / 4, bottom,
				right - glyph->width / 10, bottom + MAX(4, glyph->height / 6),
				thickness, black);
		draw_thick_line(fb, right - glyph->width / 10,
				bottom + MAX(4, glyph->height / 6),
				right - glyph->width / 3,
				bottom + MAX(5, glyph->height / 5),
				thickness, black);
		break;
	case POLISH_MARK_STROKE:
		mid_y = top + glyph->height * 3 / 5;
		draw_thick_line(fb, left, mid_y + MAX(1, glyph->height / 12),
				right, mid_y - MAX(1, glyph->height / 12),
				thickness, black);
		break;
	}

	return glyph->xAdvance;
}

static int draw_ellipsis(const struct fb_mono *fb, const GFXfont *font,
			 int x, int baseline_y, bool black)
{
	const GFXglyph *period = glyph_for_char(font, '.');
	int advance;

	if (period == NULL) {
		return 0;
	}

	advance = period->xAdvance;
	draw_gfx_char(fb, font, x, baseline_y, '.', black);
	draw_gfx_char(fb, font, x + advance, baseline_y, '.', black);
	draw_gfx_char(fb, font, x + advance * 2, baseline_y, '.', black);

	return advance * 3;
}

static int degree_radius(const GFXfont *font)
{
	int ascent = font_ascent(font);

	return (font == &ModeNine18pt7b || font == &ModeNine24pt7b) ?
	       MAX(4, ascent / 6) : MAX(3, ascent / 7);
}

static int draw_degree(const struct fb_mono *fb, const GFXfont *font,
		       int x, int baseline_y, bool black)
{
	int ascent = font_ascent(font);
	int radius = degree_radius(font);
	int thickness = MAX(1, radius / 2);
	int center_x = x + radius - 1;
	int center_y = baseline_y - ascent + radius + 3;
	int outer = radius * radius;
	int inner = MAX(0, radius - thickness);
	int inner_sq = inner * inner;

	for (int yy = -radius; yy <= radius; yy++) {
		for (int xx = -radius; xx <= radius; xx++) {
			int distance_sq = xx * xx + yy * yy;

			if (distance_sq <= outer && distance_sq >= inner_sq) {
				fb_mono_pixel(fb, center_x + xx, center_y + yy, black);
			}
		}
	}

	return radius * 2 + 3;
}

static int degree_advance(const GFXfont *font)
{
	int radius = degree_radius(font);

	return radius * 2 + 3;
}

int fb_mono_text_width(const char *text, int scale)
{
	const GFXfont *font = font_for_scale(scale);
	int width = 0;

	while (*text != '\0') {
		size_t used;
		char base;
		enum polish_mark mark;
		const GFXglyph *glyph;

		if (polish_glyph_from_utf8((const unsigned char *)text, &used, &base,
					   &mark)) {
			glyph = glyph_for_char(font, base);
			if (glyph != NULL) {
				width += glyph_advance(glyph, base);
			}
			text += used;
			continue;
		}
		if ((uint8_t)text[0] == 0xe2U && (uint8_t)text[1] == 0x80U &&
		    (uint8_t)text[2] == 0xa6U) {
			const GFXglyph *period = glyph_for_char(font, '.');

			if (period != NULL) {
				width += period->xAdvance * 3;
			}
			text += 3;
			continue;
		}
		if ((uint8_t)text[0] == 0xc2U && (uint8_t)text[1] == 0xb0U) {
			width += degree_advance(font);
			text += 2;
			continue;
		}
		glyph = glyph_for_char(font, *text);
		if (glyph != NULL) {
			width += glyph_advance(glyph, *text);
		}
		text++;
	}

	return width;
}

void fb_mono_draw_text_color(const struct fb_mono *fb, int x, int y, const char *text,
			     int scale, bool black)
{
	const GFXfont *font = font_for_scale(scale);
	int baseline_y = y + font_ascent(font);

	while (*text != '\0') {
		size_t used;
		char base;
		enum polish_mark mark;

		if (polish_glyph_from_utf8((const unsigned char *)text, &used, &base,
					   &mark)) {
			x += draw_polish_char(fb, font, x, baseline_y, base, mark, black);
			text += used;
			continue;
		}
		if ((uint8_t)text[0] == 0xe2U && (uint8_t)text[1] == 0x80U &&
		    (uint8_t)text[2] == 0xa6U) {
			x += draw_ellipsis(fb, font, x, baseline_y, black);
			text += 3;
			continue;
		}
		if ((uint8_t)text[0] == 0xc2U && (uint8_t)text[1] == 0xb0U) {
			x += draw_degree(fb, font, x, baseline_y, black);
			text += 2;
			continue;
		}
		if (*text != ' ') {
			if (*text == 'R') {
				draw_plain_r(fb, font, x, baseline_y, black);
				if (font_needs_synthetic_bold(font)) {
					draw_plain_r(fb, font, x + 1, baseline_y,
						     black);
				}
			} else {
				draw_gfx_char(fb, font, x, baseline_y, *text, black);
				if (font_needs_synthetic_bold(font)) {
					draw_gfx_char(fb, font, x + 1, baseline_y,
						      *text, black);
				}
			}
		}
		if ((uint8_t)*text >= font->first && (uint8_t)*text <= font->last) {
			const GFXglyph *glyph = &font->glyph[(uint8_t)*text - font->first];

			x += glyph_advance(glyph, *text);
		}
		text++;
	}
}

void fb_mono_draw_text(const struct fb_mono *fb, int x, int y, const char *text, int scale)
{
	fb_mono_draw_text_color(fb, x, y, text, scale, true);
}
