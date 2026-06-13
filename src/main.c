#include "epaper_uc8179.h"
#include "fb_mono.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

#define PARTIAL_X 128
#define PARTIAL_Y 320
#define PARTIAL_W 240
#define PARTIAL_H 96

static uint8_t framebuffer[EPAPER_UC8179_BUFFER_SIZE];
static uint8_t partial_buffer[PARTIAL_W * PARTIAL_H / 8];

static const struct fb_mono full_fb = {
	.data = framebuffer,
	.len = sizeof(framebuffer),
	.width = EPAPER_UC8179_WIDTH,
	.height = EPAPER_UC8179_HEIGHT,
};

static const struct fb_mono partial_fb = {
	.data = partial_buffer,
	.len = sizeof(partial_buffer),
	.width = PARTIAL_W,
	.height = PARTIAL_H,
};

static void render_hello_screen(void)
{
	fb_mono_clear(&full_fb, true);
	fb_mono_fill_rect(&full_fb, 28, 28, EPAPER_UC8179_WIDTH - 56, 6, true);
	fb_mono_fill_rect(&full_fb, 28, EPAPER_UC8179_HEIGHT - 34,
			  EPAPER_UC8179_WIDTH - 56, 6, true);
	fb_mono_fill_rect(&full_fb, 28, 28, 6, EPAPER_UC8179_HEIGHT - 56, true);
	fb_mono_fill_rect(&full_fb, EPAPER_UC8179_WIDTH - 34, 28, 6,
			  EPAPER_UC8179_HEIGHT - 56, true);
	fb_mono_draw_text(&full_fb, 128, 120, "HELLO,", 10);
	fb_mono_draw_text(&full_fb, 128, 216, "ZEPHYR!", 10);
	fb_mono_fill_rect(&full_fb, PARTIAL_X, PARTIAL_Y, PARTIAL_W, PARTIAL_H, false);
	fb_mono_fill_rect(&full_fb, PARTIAL_X, PARTIAL_Y, PARTIAL_W, 4, true);
	fb_mono_fill_rect(&full_fb, PARTIAL_X, PARTIAL_Y + PARTIAL_H - 4, PARTIAL_W, 4, true);
	fb_mono_fill_rect(&full_fb, PARTIAL_X, PARTIAL_Y, 4, PARTIAL_H, true);
	fb_mono_fill_rect(&full_fb, PARTIAL_X + PARTIAL_W - 4, PARTIAL_Y, 4, PARTIAL_H, true);
}

static void render_partial_patch(void)
{
	fb_mono_clear(&partial_fb, true);
	fb_mono_fill_rect(&partial_fb, 0, 0, PARTIAL_W, 5, true);
	fb_mono_fill_rect(&partial_fb, 0, PARTIAL_H - 5, PARTIAL_W, 5, true);
	fb_mono_fill_rect(&partial_fb, 0, 0, 5, PARTIAL_H, true);
	fb_mono_fill_rect(&partial_fb, PARTIAL_W - 5, 0, 5, PARTIAL_H, true);
	fb_mono_draw_text(&partial_fb, 24, 24, "AREA", 6);

	for (int x = 16; x < PARTIAL_W - 16; x += 24) {
		fb_mono_fill_rect(&partial_fb, x, 72, 12, 10, true);
	}
}

static int write_and_refresh_full(const char *label)
{
	int ret;

	LOG_INF("%s: write full framebuffer", label);
	ret = epaper_uc8179_write_framebuffer(framebuffer, sizeof(framebuffer));
	if (ret != 0) {
		LOG_ERR("%s: framebuffer write failed: %d", label, ret);
		return ret;
	}

	LOG_INF("%s: refresh", label);
	ret = epaper_uc8179_refresh();
	if (ret != 0) {
		LOG_ERR("%s: refresh failed: %d", label, ret);
		return ret;
	}

	return 0;
}

static int test_full_refresh(void)
{
	int ret;

	LOG_INF("Test 1: full init + full framebuffer refresh");
	ret = epaper_uc8179_init();
	if (ret != 0) {
		LOG_ERR("Panel init failed: %d", ret);
		return ret;
	}

	render_hello_screen();
	return write_and_refresh_full("full");
}

static int test_clear_and_wake(void)
{
	int ret;

	LOG_INF("Test 2: clear black");
	ret = epaper_uc8179_clear(false, true);
	if (ret != 0) {
		LOG_ERR("Black clear failed: %d", ret);
		return ret;
	}

	k_sleep(K_SECONDS(4));

	LOG_INF("Test 3: clear white");
	ret = epaper_uc8179_clear(true, true);
	if (ret != 0) {
		LOG_ERR("White clear failed: %d", ret);
		return ret;
	}

	k_sleep(K_SECONDS(4));

	LOG_INF("Test 4: deep sleep + wake");
	ret = epaper_uc8179_deep_sleep();
	if (ret != 0) {
		LOG_ERR("Deep sleep failed: %d", ret);
		return ret;
	}

	LOG_INF("State after sleep: %d", epaper_uc8179_get_state());
	k_sleep(K_SECONDS(4));

	ret = epaper_uc8179_wake();
	if (ret != 0) {
		LOG_ERR("Wake failed: %d", ret);
		return ret;
	}
	LOG_INF("State after wake: %d", epaper_uc8179_get_state());

	render_hello_screen();
	return write_and_refresh_full("wake");
}

static int test_fast_mode(void)
{
	int ret;

	LOG_INF("Test 5: fast LUT init + full refresh");
	ret = epaper_uc8179_init_fast();
	if (ret != 0) {
		LOG_ERR("Fast init failed: %d", ret);
		return ret;
	}

	render_hello_screen();
	fb_mono_fill_rect(&full_fb, 430, 324, 220, 60, true);
	fb_mono_fill_rect(&full_fb, 442, 336, 196, 36, false);

	return write_and_refresh_full("fast");
}

static int test_partial_update(void)
{
	int ret;

	LOG_INF("Test 6: draw_window from standalone window buffer");
	render_partial_patch();

	ret = epaper_uc8179_draw_window(PARTIAL_X, PARTIAL_Y, PARTIAL_W, PARTIAL_H,
					partial_buffer, sizeof(partial_buffer));
	if (ret != 0) {
		LOG_ERR("Partial draw failed: %d", ret);
		return ret;
	}

	return 0;
}

static int test_partial_from_framebuffer(void)
{
	int ret;
	const uint16_t x = 408;
	const uint16_t y = 320;
	const uint16_t w = 240;
	const uint16_t h = 96;

	LOG_INF("Test 7: draw_window_from_framebuffer");
	fb_mono_fill_rect(&full_fb, x, y, w, h, true);
	fb_mono_fill_rect(&full_fb, x + 8, y + 8, w - 16, h - 16, false);
	fb_mono_fill_rect(&full_fb, x + 24, y + 28, w - 48, 12, true);
	fb_mono_fill_rect(&full_fb, x + 24, y + 56, w - 48, 12, true);

	LOG_INF("BUSY before framebuffer-window draw: %d", epaper_uc8179_is_busy());
	ret = epaper_uc8179_draw_window_from_framebuffer(x, y, w, h,
							 framebuffer, sizeof(framebuffer));
	if (ret != 0) {
		LOG_ERR("Framebuffer-window draw failed: %d", ret);
		return ret;
	}
	LOG_INF("BUSY after framebuffer-window draw: %d", epaper_uc8179_is_busy());

	return 0;
}

int main(void)
{
	int ret;

	LOG_INF("Seeed ePaper display driver test starting");

	ret = test_full_refresh();
	if (ret != 0) {
		return 0;
	}
	k_sleep(K_SECONDS(6));

	ret = test_clear_and_wake();
	if (ret != 0) {
		return 0;
	}
	k_sleep(K_SECONDS(6));

	ret = test_fast_mode();
	if (ret != 0) {
		return 0;
	}
	k_sleep(K_SECONDS(6));

	ret = test_partial_update();
	if (ret != 0) {
		return 0;
	}
	k_sleep(K_SECONDS(6));

	ret = test_partial_from_framebuffer();
	if (ret != 0) {
		return 0;
	}
	k_sleep(K_SECONDS(6));

	ret = epaper_uc8179_deep_sleep();
	if (ret != 0) {
		LOG_ERR("Final deep sleep failed: %d", ret);
		return 0;
	}

	LOG_INF("Driver test done");

	while (1) {
		k_sleep(K_SECONDS(60));
	}
}
