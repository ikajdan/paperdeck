#include "app_config.h"
#include "dashboard.h"
#include "dashboard_private.h"
#include "epaper_uc8179.h"
#include "fb_mono.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(dashboard, LOG_LEVEL_INF);

static uint8_t framebuffer[EPAPER_UC8179_BUFFER_SIZE];

static const struct fb_mono fb = {
	.data = framebuffer,
	.len = sizeof(framebuffer),
	.width = EPAPER_UC8179_WIDTH,
	.height = EPAPER_UC8179_HEIGHT,
};

struct hourly_forecast forecast[FORECAST_ITEMS] = {
	{ "09:00", "22 °C", "sunny" },
	{ "15:00", "25 °C", "rainy" },
	{ "21:00", "20 °C", "clear-night" },
};

struct agenda_item agenda[MAX_AGENDA_ITEMS];
size_t agenda_count;
char agenda_placeholder[32] = "NO EVENTS";
bool today_available = true;
char today_placeholder[32] = "UNAVAILABLE";
bool forecast_available = true;
char forecast_placeholder[32] = "UNAVAILABLE";
char ha_response_buf[HA_RESPONSE_BUF_SIZE];
char today_weekday[10] = "SUNDAY";
char today_date[12] = "21 JUN";
char today_time[8] = "--:--";
char today_namedays[96];
char today_temperature[12] = "-- °C";
char today_condition[16] = "WEATHER";
char today_weather_state[WEATHER_STATE_MAX] = "cloudy";
int today_year;
int today_month;
int today_day;
bool today_date_valid;
uint32_t today_seconds_until_midnight;
static bool dashboard_error_active;

static bool placeholder_is_error(const char *placeholder)
{
	return placeholder[0] != '\0' && strcmp(placeholder, "NO EVENTS") != 0;
}

static void set_agenda_placeholder(const char *placeholder, bool is_error)
{
	agenda_count = 0U;
	snprintk(agenda_placeholder, sizeof(agenda_placeholder), "%s", placeholder);
	dashboard_error_active |= is_error;
}

static void set_today_placeholder(const char *placeholder, bool is_error)
{
	today_available = false;
	snprintk(today_placeholder, sizeof(today_placeholder), "%s", placeholder);
	dashboard_error_active |= is_error;
}

static void set_forecast_placeholder(const char *placeholder, bool is_error)
{
	forecast_available = false;
	snprintk(forecast_placeholder, sizeof(forecast_placeholder), "%s",
		 placeholder);
	dashboard_error_active |= is_error;
}

void clear_agenda(const char *placeholder)
{
	set_agenda_placeholder(placeholder, placeholder_is_error(placeholder));
}

void clear_today(const char *placeholder)
{
	set_today_placeholder(placeholder, placeholder_is_error(placeholder));
}

void clear_forecast(const char *placeholder)
{
	set_forecast_placeholder(placeholder, placeholder_is_error(placeholder));
}

void clear_forecast_optional(const char *placeholder)
{
	set_forecast_placeholder(placeholder, false);
}

static void display_dashboard(void)
{
	int ret;

	dashboard_render(&fb);

#if PAPERDECK_GRAY4_DASHBOARD
	ret = epaper_uc8179_draw_gray4_from_mono_framebuffer(framebuffer,
							     sizeof(framebuffer),
							     DASHBOARD_DRAWN_PIXEL_GRAY,
							     DASHBOARD_CLEAR_PIXEL_GRAY);
#else
	ret = epaper_uc8179_init();
	if (ret == 0) {
		ret = epaper_uc8179_write_framebuffer(framebuffer, sizeof(framebuffer));
	}
	if (ret == 0) {
		ret = epaper_uc8179_refresh();
	}
#endif
	if (ret != 0) {
		LOG_ERR("Dashboard refresh failed: %d", ret);
		dashboard_error_active = true;
		return;
	}

	ret = epaper_uc8179_deep_sleep();
	if (ret != 0) {
		LOG_ERR("Panel sleep failed: %d", ret);
		dashboard_error_active = true;
	}
}

void dashboard_set_offline(void)
{
	clear_today("WIFI OFFLINE");
	clear_forecast("WIFI OFFLINE");
	clear_agenda("WIFI OFFLINE");
}

void dashboard_fetch_home_assistant(void)
{
	dashboard_fetch_today_info();
	dashboard_fetch_weather_info();
	dashboard_fetch_calendar_events();
}

void dashboard_display(void)
{
	display_dashboard();
}

void dashboard_clear_error(void)
{
	dashboard_error_active = false;
}

bool dashboard_has_error(void)
{
	return dashboard_error_active;
}

uint32_t dashboard_sleep_seconds(void)
{
	uint32_t interval = MAX(1U, (uint32_t)PAPERDECK_HA_FETCH_INTERVAL_SECONDS);
	uint32_t error_interval =
		MAX(1U, (uint32_t)PAPERDECK_ERROR_RETRY_INTERVAL_SECONDS);

	if (dashboard_error_active) {
		return error_interval;
	}

	if (today_seconds_until_midnight == 0U) {
		return interval;
	}
	if (today_seconds_until_midnight <= 60U) {
		return MIN(interval, 10U);
	}

	return MIN(interval, today_seconds_until_midnight);
}
