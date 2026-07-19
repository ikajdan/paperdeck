#ifndef DASHBOARD_PRIVATE_H
#define DASHBOARD_PRIVATE_H

#include "fb_mono.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PAPERDECK_GRAY4_DASHBOARD 1
#define DASHBOARD_DRAWN_PIXEL_GRAY 3U
#define DASHBOARD_CLEAR_PIXEL_GRAY 0U

#define LEFT_X 24
#define LEFT_Y 24
#define LEFT_W 356
#define LEFT_H 210
#define RIGHT_X 404
#define RIGHT_Y 24
#define RIGHT_W 372
#define RIGHT_H 432
#define FORECAST_X 24
#define FORECAST_Y 258
#define FORECAST_W 356
#define FORECAST_H 198
#define HA_RESPONSE_BUF_SIZE 8192
#define HA_PATH_BUF_SIZE 256
#define HA_AUTH_HEADER_SIZE 256
#define HA_CALENDAR_ENTITY_BUF_SIZE 64
#define MAX_AGENDA_ITEMS 4
#define AGENDA_TITLE_DISPLAY_MAX 17U
#define NAMEDAYS_DISPLAY_MAX 24U
#define WEATHER_CONDITION_DISPLAY_MAX 12U
#define WEATHER_STATE_MAX 20U
#define FORECAST_ITEMS 3U
#define FORECAST_MAX_DELTA_MINUTES (24 * 60)
#define ELLIPSIS_UTF8 "\xe2\x80\xa6"
#define ELLIPSIS_UTF8_LEN 3U

#define COLOR_BLACK true
#define COLOR_WHITE false

struct hourly_forecast {
	char period[6];
	char temp[12];
	char condition[WEATHER_STATE_MAX];
};

struct agenda_item {
	char month[4];
	char day[3];
	char time[10];
	char title[48];
	uint64_t sort_key;
};

extern struct hourly_forecast forecast[FORECAST_ITEMS];
extern struct agenda_item agenda[MAX_AGENDA_ITEMS];
extern size_t agenda_count;
extern char agenda_placeholder[32];
extern bool today_available;
extern char today_placeholder[32];
extern bool forecast_available;
extern char forecast_placeholder[32];
extern char ha_response_buf[HA_RESPONSE_BUF_SIZE];
extern char today_weekday[10];
extern char today_date[12];
extern char today_time[8];
extern char today_namedays[96];
extern char today_temperature[12];
extern char today_condition[16];
extern char today_weather_state[WEATHER_STATE_MAX];
extern int today_year;
extern int today_month;
extern int today_day;
extern bool today_date_valid;
extern uint32_t today_seconds_until_midnight;

void clear_agenda(const char *placeholder);
void clear_today(const char *placeholder);
void clear_forecast(const char *placeholder);
void clear_forecast_optional(const char *placeholder);

void dashboard_fetch_calendar_events(void);
void dashboard_fetch_today_info(void);
void dashboard_fetch_weather_info(void);
void dashboard_render(const struct fb_mono *fb);

#endif
