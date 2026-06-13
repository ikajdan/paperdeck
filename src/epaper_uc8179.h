#ifndef EPAPER_UC8179_H
#define EPAPER_UC8179_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EPAPER_UC8179_WIDTH 800
#define EPAPER_UC8179_HEIGHT 480
#define EPAPER_UC8179_BUFFER_SIZE (EPAPER_UC8179_WIDTH * EPAPER_UC8179_HEIGHT / 8)

enum epaper_uc8179_state {
	EPAPER_UC8179_STATE_OFF,
	EPAPER_UC8179_STATE_READY,
	EPAPER_UC8179_STATE_SLEEPING,
};

enum epaper_uc8179_refresh_mode {
	EPAPER_UC8179_REFRESH_FULL,
	EPAPER_UC8179_REFRESH_FAST,
	EPAPER_UC8179_REFRESH_PARTIAL,
};

int epaper_uc8179_init(void);
int epaper_uc8179_init_fast(void);
int epaper_uc8179_wake(void);
enum epaper_uc8179_state epaper_uc8179_get_state(void);
int epaper_uc8179_set_refresh_mode(enum epaper_uc8179_refresh_mode mode);
enum epaper_uc8179_refresh_mode epaper_uc8179_get_refresh_mode(void);
bool epaper_uc8179_is_busy(void);
int epaper_uc8179_set_temperature(int8_t celsius);
int epaper_uc8179_write_previous(const uint8_t *framebuffer, size_t len);
int epaper_uc8179_write_current(const uint8_t *framebuffer, size_t len);
int epaper_uc8179_write_framebuffer(const uint8_t *framebuffer, size_t len);
/* Partial writes require x and w to be byte-aligned: multiples of 8 pixels. */
int epaper_uc8179_write_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			       const uint8_t *buffer, size_t len);
/* Copies a byte-aligned window from a full 800 x 480 framebuffer. */
int epaper_uc8179_write_window_from_framebuffer(uint16_t x, uint16_t y,
						uint16_t w, uint16_t h,
						const uint8_t *framebuffer,
						size_t len);
int epaper_uc8179_draw_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			      const uint8_t *buffer, size_t len);
int epaper_uc8179_draw_window_from_framebuffer(uint16_t x, uint16_t y,
					       uint16_t w, uint16_t h,
					       const uint8_t *framebuffer,
					       size_t len);
int epaper_uc8179_write_solid(uint8_t value);
int epaper_uc8179_clear(bool white, bool refresh);
int epaper_uc8179_refresh(void);
/* Partial refresh clips to the screen and expands x/w to byte boundaries. */
int epaper_uc8179_refresh_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
int epaper_uc8179_power_off(void);
int epaper_uc8179_deep_sleep(void);
int epaper_uc8179_sleep(void);

#endif
