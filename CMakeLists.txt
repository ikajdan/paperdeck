cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(paperdeck)

foreach(setting
    PAPERDECK_WIFI_SSID
    PAPERDECK_HA_HOST
    PAPERDECK_HA_TOKEN
    PAPERDECK_HA_CALENDAR_ENTITY
    PAPERDECK_HA_DATE_TIME_ENTITY
    PAPERDECK_HA_NAMEDAYS_ENTITY
    PAPERDECK_HA_WEATHER_ENTITY
)
  if("${CONFIG_${setting}}" STREQUAL "")
    message(FATAL_ERROR "CONFIG_${setting} must be set")
  endif()
endforeach()

target_sources(app PRIVATE
	src/epaper_uc8179.c
	src/calendar_quirks.c
	src/dashboard.c
	src/dashboard_ha.c
	src/dashboard_render.c
	src/fb_mono.c
	src/http_fetch.c
	src/main.c
	src/net_wifi.c
	src/power_sleep.c
)
