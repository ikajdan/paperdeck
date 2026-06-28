#include "dashboard_private.h"
#include "weather_icons.h"

#include <string.h>

#include <zephyr/sys/util.h>

static void draw_rect(const struct fb_mono *fb, int x, int y, int w, int h,
			      int thickness, bool black)
{
	fb_mono_fill_rect(fb, x, y, w, thickness, black);
	fb_mono_fill_rect(fb, x, y + h - thickness, w, thickness, black);
	fb_mono_fill_rect(fb, x, y, thickness, h, black);
	fb_mono_fill_rect(fb, x + w - thickness, y, thickness, h, black);
}

static void draw_section(const struct fb_mono *fb, int x, int y, int w, int h,
				 const char *title)
{
	draw_rect(fb, x, y, w, h, 3, COLOR_BLACK);
	fb_mono_fill_rect(fb, x, y, w, 34, COLOR_BLACK);
	fb_mono_draw_text_color(fb, x + 14, y + 6, title, 3, COLOR_WHITE);
}

static bool should_skip_repeated_error(const char *placeholder,
				       const char **drawn_error)
{
	if (placeholder[0] == '\0' || strcmp(placeholder, "NO EVENTS") == 0) {
		return false;
	}
	if (*drawn_error != NULL && strcmp(*drawn_error, placeholder) == 0) {
		return true;
	}

	*drawn_error = placeholder;
	return false;
}

static const uint8_t *weather_icon_for_state(const char *state)
{
	if (strcmp(state, "sunny") == 0) {
		return weather_icon_sun;
	}
	if (strcmp(state, "clear-night") == 0) {
		return weather_icon_moon_star;
	}
	if (strcmp(state, "cloudy") == 0) {
		return weather_icon_cloudy;
	}
	if (strcmp(state, "cloudy-night") == 0 ||
	    strcmp(state, "partlycloudy-night") == 0) {
		return weather_icon_cloud_moon;
	}
	if (strcmp(state, "partlycloudy") == 0) {
		return weather_icon_cloud_sun;
	}
	if (strcmp(state, "fog") == 0) {
		return weather_icon_cloud_fog;
	}
	if (strcmp(state, "hail") == 0) {
		return weather_icon_cloud_hail;
	}
	if (strcmp(state, "lightning") == 0 ||
	    strcmp(state, "lightning-rainy") == 0) {
		return weather_icon_cloud_lightning;
	}
	if (strcmp(state, "pouring") == 0 || strcmp(state, "rainy") == 0) {
		return weather_icon_cloud_rain;
	}
	if (strcmp(state, "pouring-night") == 0 ||
	    strcmp(state, "rainy-night") == 0) {
		return weather_icon_cloud_moon_rain;
	}
	if (strcmp(state, "snowy") == 0 || strcmp(state, "snowy-rainy") == 0) {
		return weather_icon_cloud_snow;
	}
	if (strcmp(state, "windy") == 0 || strcmp(state, "windy-variant") == 0) {
		return weather_icon_cloud_rain_wind;
	}
	if (strcmp(state, "exceptional") == 0) {
		return weather_icon_haze;
	}

	return weather_icon_cloud;
}

static void draw_left_panel(const struct fb_mono *fb, const char **drawn_error)
{
	int text_w;
	int x;

	draw_section(fb, LEFT_X, LEFT_Y, LEFT_W, LEFT_H, "TODAY");

	if (!today_available) {
		if (should_skip_repeated_error(today_placeholder, drawn_error)) {
			return;
		}
		text_w = fb_mono_text_width(today_placeholder, 4);
		x = LEFT_X + MAX(0, (LEFT_W - text_w) / 2);
		fb_mono_draw_text_color(fb, x, LEFT_Y + 102, today_placeholder, 4,
					COLOR_BLACK);
		return;
	}

	fb_mono_draw_text_color(fb, LEFT_X + 20, LEFT_Y + 46, today_weekday, 5,
				COLOR_BLACK);
	fb_mono_draw_text_color(fb, LEFT_X + 22, LEFT_Y + 84, today_date, 4,
				COLOR_BLACK);
	fb_mono_draw_text_color(fb, LEFT_X + 22, LEFT_Y + 123,
				today_temperature, 5,
				COLOR_BLACK);
	fb_mono_draw_bitmap(fb, LEFT_X + 152, LEFT_Y + 115,
			    weather_icon_for_state(today_weather_state),
			    WEATHER_ICON_WIDTH, WEATHER_ICON_HEIGHT,
			    WEATHER_ICON_STRIDE, COLOR_BLACK);
	fb_mono_draw_text_color(fb, LEFT_X + 22, LEFT_Y + 174, today_namedays,
				2, COLOR_BLACK);
}

static void draw_forecast(const struct fb_mono *fb, const char **drawn_error)
{
	const int card_w = 98;
	const int card_gap = 14;
	int text_w;
	int placeholder_x;

	draw_section(fb, FORECAST_X, FORECAST_Y, FORECAST_W, FORECAST_H,
		     "FORECAST");

	if (!forecast_available) {
		if (should_skip_repeated_error(forecast_placeholder, drawn_error)) {
			return;
		}
		text_w = fb_mono_text_width(forecast_placeholder, 4);
		placeholder_x = FORECAST_X + MAX(0, (FORECAST_W - text_w) / 2);
		fb_mono_draw_text_color(fb, placeholder_x, FORECAST_Y + 98,
					forecast_placeholder, 4, COLOR_BLACK);
		return;
	}

	for (size_t i = 0U; i < FORECAST_ITEMS; i++) {
		int x = FORECAST_X + 14 + (int)i * (card_w + card_gap);
		int y = FORECAST_Y + 48;

		if (i > 0U) {
			fb_mono_fill_rect(fb, x - 7, y + 12, 2, 112,
					  COLOR_BLACK);
		}

		fb_mono_draw_text_color(fb, x + 14, y + 8, forecast[i].period, 2,
					COLOR_BLACK);
		fb_mono_draw_text_color(fb, x + 16, y + 104, forecast[i].temp, 4,
					COLOR_BLACK);
		fb_mono_draw_bitmap(fb, x + (card_w - WEATHER_ICON_WIDTH) / 2,
				    y + 44,
				    weather_icon_for_state(forecast[i].condition),
				    WEATHER_ICON_WIDTH, WEATHER_ICON_HEIGHT,
				    WEATHER_ICON_STRIDE, COLOR_BLACK);
	}
}

static void draw_agenda(const struct fb_mono *fb, const char **drawn_error)
{
	const int date_col_w = 76;

	draw_section(fb, RIGHT_X, RIGHT_Y, RIGHT_W, RIGHT_H, "CALENDAR");

	if (agenda_count == 0U) {
		int text_w;
		int x;

		if (should_skip_repeated_error(agenda_placeholder, drawn_error)) {
			return;
		}
		text_w = fb_mono_text_width(agenda_placeholder, 4);
		x = RIGHT_X + MAX(0, (RIGHT_W - text_w) / 2);
		fb_mono_draw_text_color(fb, x, RIGHT_Y + 214, agenda_placeholder, 4,
					COLOR_BLACK);
		return;
	}

	for (size_t i = 0U; i < agenda_count; i++) {
		int x = RIGHT_X + 12;
		int y = RIGHT_Y + 58 + (int)i * 92;
		int day_x = x + MAX(0, (date_col_w -
				 fb_mono_text_width(agenda[i].day, 5)) / 2);
		int month_x = x + MAX(0, (date_col_w -
				   fb_mono_text_width(agenda[i].month, 2)) / 2);

		fb_mono_draw_text_color(fb, day_x, y, agenda[i].day, 5,
					COLOR_BLACK);
		fb_mono_draw_text_color(fb, month_x, y + 41,
					agenda[i].month, 2,
					COLOR_BLACK);
		fb_mono_fill_rect(fb, x + 78, y, 2, 61, COLOR_BLACK);
		fb_mono_draw_text_color(fb, x + 92, y + 3,
					agenda[i].title, 4,
					COLOR_BLACK);
		fb_mono_draw_text_color(fb, x + 92, y + 40,
					agenda[i].time, 2,
					COLOR_BLACK);
	}
}

void dashboard_render(const struct fb_mono *fb)
{
	const char *drawn_error = NULL;

	fb_mono_clear(fb, true);
	draw_left_panel(fb, &drawn_error);
	draw_forecast(fb, &drawn_error);
	draw_agenda(fb, &drawn_error);
}
