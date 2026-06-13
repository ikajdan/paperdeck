cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(seeed_display)

target_sources(app PRIVATE
	src/epaper_uc8179.c
	src/fb_mono.c
	src/main.c
)
