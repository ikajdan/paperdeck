#include "epaper_uc8179.h"

#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(epaper_uc8179, LOG_LEVEL_INF);

#define EPD_NODE DT_COMPAT_GET_ANY_STATUS_OKAY(seeed_xiao_epaper_uc8179)
#define SPI_NODE DT_ALIAS(epaper_spi)

#define UC8179_CMD_PANEL_SETTING 0x00
#define UC8179_CMD_POWER_SETTING 0x01
#define UC8179_CMD_POWER_OFF 0x02
#define UC8179_CMD_POWER_ON 0x04
#define UC8179_CMD_BOOSTER_SOFT_START 0x06
#define UC8179_CMD_DEEP_SLEEP 0x07
#define UC8179_CMD_DATA_START_PREVIOUS 0x10
#define UC8179_CMD_DISPLAY_REFRESH 0x12
#define UC8179_CMD_DATA_START_CURRENT 0x13
#define UC8179_CMD_DUSPI 0x15
#define UC8179_CMD_LUT_VCOM 0x20
#define UC8179_CMD_LUT_WW 0x21
#define UC8179_CMD_LUT_KW 0x22
#define UC8179_CMD_LUT_WK 0x23
#define UC8179_CMD_LUT_KK 0x24
#define UC8179_CMD_LUT_BD 0x25
#define UC8179_CMD_PLL_CONTROL 0x30
#define UC8179_CMD_DUSPI2 0x52
#define UC8179_CMD_TEMPERATURE_SENSOR_ENABLE 0x41
#define UC8179_CMD_VCOM_DATA_INTERVAL 0x50
#define UC8179_CMD_TCON_SETTING 0x60
#define UC8179_CMD_RESOLUTION 0x61
#define UC8179_CMD_VCOM_DC 0x82
#define UC8179_CMD_PARTIAL_WINDOW 0x90
#define UC8179_CMD_PARTIAL_IN 0x91
#define UC8179_CMD_PARTIAL_OUT 0x92
#define UC8179_CMD_CASCADE_SETTING 0xe0
#define UC8179_CMD_POWER_SAVING 0xe3
#define UC8179_CMD_FORCE_TEMPERATURE 0xe5

#define UC8179_PANEL_FULL 0x1f
#define UC8179_PANEL_FAST_LUT 0x3f
#define UC8179_LUT_BYTES 42U
#define UC8179_GRAY4_PIXELS_PER_BYTE 2U
#define UC8179_GRAY4_PIXELS_PER_OUTPUT_BYTE 8U
#define UC8179_SLEEP_CHECK_CODE 0xa5

#define EPD_RESET_TIMEOUT K_SECONDS(5)
#define EPD_POWER_ON_TIMEOUT K_SECONDS(5)
#define EPD_POWER_OFF_TIMEOUT K_SECONDS(5)
#define EPD_REFRESH_TIMEOUT K_SECONDS(20)
#define EPD_PARTIAL_REFRESH_TIMEOUT K_SECONDS(5)
#define EPD_SOLID_CHUNK_SIZE 32
#define EPD_PARTIAL_ALIGN_PIXELS 8

static const uint8_t lut_vcom[] = {
	0x26, 0x0f, 0x18, 0x18, 0x14, 0x01, 0x00, 0x0a, 0x00, 0x00, 0x00, 0x01,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t lut_ww[] = {
	0x55, 0x06, 0x0c, 0x17, 0x02, 0x01, 0x2a, 0x02, 0x1c, 0x02, 0x0d, 0x01,
	0x80, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t lut_kw[] = {
	0x55, 0x06, 0x0c, 0x17, 0x02, 0x01, 0x2a, 0x02, 0x1c, 0x02, 0x0d, 0x01,
	0x80, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t lut_wk[] = {
	0xaa, 0x06, 0x0c, 0x17, 0x02, 0x01, 0x15, 0x02, 0x1c, 0x02, 0x0d, 0x01,
	0x40, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t lut_kk[] = {
	0xaa, 0x06, 0x0c, 0x17, 0x02, 0x01, 0x15, 0x02, 0x1c, 0x02, 0x0d, 0x01,
	0x40, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t lut_vcom_gray[] = {
	0x00, 0x00, 0x06, 0x08, 0x07, 0x01, 0x00, 0x06, 0x0a, 0x0b, 0x0a, 0x01,
	0x00, 0x03, 0x03, 0x00, 0x00, 0x03, 0x00, 0x05, 0x09, 0x06, 0x06, 0x01,
	0x00, 0x02, 0x02, 0x0a, 0x0a, 0x01, 0x00, 0x0a, 0x11, 0x06, 0x07, 0x01,
	0x00, 0x02, 0x01, 0x02, 0x01, 0x01,
};

static const uint8_t lut_ww_gray[] = {
	0x15, 0x00, 0x06, 0x08, 0x07, 0x01, 0x54, 0x06, 0x0a, 0x0b, 0x0a, 0x01,
	0x90, 0x03, 0x03, 0x00, 0x00, 0x03, 0x2a, 0x05, 0x09, 0x06, 0x06, 0x01,
	0xaa, 0x02, 0x02, 0x0a, 0x0a, 0x01, 0x00, 0x0a, 0x11, 0x06, 0x07, 0x01,
	0x28, 0x02, 0x01, 0x02, 0x01, 0x01,
};

static const uint8_t lut_kw_gray[] = {
	0x2a, 0x00, 0x06, 0x08, 0x07, 0x01, 0x59, 0x06, 0x0a, 0x0b, 0x0a, 0x01,
	0x90, 0x03, 0x03, 0x00, 0x00, 0x03, 0x5a, 0x05, 0x09, 0x06, 0x06, 0x01,
	0xa8, 0x02, 0x02, 0x0a, 0x0a, 0x01, 0x45, 0x0a, 0x11, 0x06, 0x07, 0x01,
	0xa8, 0x02, 0x01, 0x02, 0x01, 0x01,
};

static const uint8_t lut_wk_gray[] = {
	0x16, 0x00, 0x06, 0x08, 0x07, 0x01, 0xa0, 0x06, 0x0a, 0x0b, 0x0a, 0x01,
	0x90, 0x03, 0x03, 0x00, 0x00, 0x03, 0x99, 0x05, 0x09, 0x06, 0x06, 0x01,
	0xa0, 0x02, 0x02, 0x0a, 0x0a, 0x01, 0x40, 0x0a, 0x11, 0x06, 0x07, 0x01,
	0x20, 0x02, 0x01, 0x02, 0x01, 0x01,
};

static const uint8_t lut_kk_gray[] = {
	0x26, 0x00, 0x06, 0x08, 0x07, 0x01, 0x6a, 0x06, 0x0a, 0x0b, 0x0a, 0x01,
	0x90, 0x03, 0x03, 0x00, 0x00, 0x03, 0x65, 0x05, 0x09, 0x06, 0x06, 0x01,
	0x50, 0x02, 0x02, 0x0a, 0x0a, 0x01, 0x10, 0x0a, 0x11, 0x06, 0x07, 0x01,
	0x10, 0x02, 0x01, 0x02, 0x01, 0x01,
};

/*
 * GxEPD2_750_GDEY075T7 custom partial LUTs. These are intentionally opt-in:
 * newer panels normally use the OTP/forced-temperature fast partial path first,
 * while earlier batches can be tested with these register LUTs for ghosting.
 */
static const uint8_t lut_partial_vcom[] = { 0x00, 30, 5, 30, 5, 1 };
static const uint8_t lut_partial_ww[] = { 0x00, 30, 5, 30, 5, 1 };
static const uint8_t lut_partial_kw[] = { 0x5a, 30, 5, 30, 5, 1 };
static const uint8_t lut_partial_wk[] = { 0x84, 30, 5, 30, 5, 1 };
static const uint8_t lut_partial_kk[] = { 0x00, 30, 5, 30, 5, 1 };
static const uint8_t lut_partial_bd[] = { 0x00, 30, 5, 30, 5, 1 };

static const struct gpio_dt_spec cs = GPIO_DT_SPEC_GET(EPD_NODE, cs_gpios);
static const struct gpio_dt_spec dc = GPIO_DT_SPEC_GET(EPD_NODE, dc_gpios);
static const struct gpio_dt_spec reset = GPIO_DT_SPEC_GET(EPD_NODE, reset_gpios);
static const struct gpio_dt_spec busy = GPIO_DT_SPEC_GET(EPD_NODE, busy_gpios);
static const struct device *const spi_dev = DEVICE_DT_GET(SPI_NODE);

static const struct spi_config spi_cfg = {
	.frequency = 4000000,
	.operation = SPI_WORD_SET(8) | SPI_TRANSFER_MSB,
};

static enum epaper_uc8179_state driver_state = EPAPER_UC8179_STATE_OFF;
static enum epaper_uc8179_refresh_mode refresh_mode = EPAPER_UC8179_REFRESH_FULL;
static bool bus_configured;

static int gpio_out(const struct gpio_dt_spec *spec, int value)
{
	return gpio_pin_set_dt(spec, value);
}

static int spi_write_byte(uint8_t byte)
{
	const struct spi_buf tx_buf = {
		.buf = &byte,
		.len = 1,
	};
	const struct spi_buf_set tx = {
		.buffers = &tx_buf,
		.count = 1,
	};

	return spi_write(spi_dev, &spi_cfg, &tx);
}

static int write_command(uint8_t command)
{
	int ret;

	gpio_out(&dc, 0);
	gpio_out(&cs, 1);
	ret = spi_write_byte(command);
	gpio_out(&cs, 0);

	return ret;
}

static int write_data(uint8_t data)
{
	int ret;

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);
	ret = spi_write_byte(data);
	gpio_out(&cs, 0);

	return ret;
}

static int write_data_buffer(const uint8_t *data, size_t len)
{
	int ret;
	const struct spi_buf tx_buf = {
		.buf = (void *)data,
		.len = len,
	};
	const struct spi_buf_set tx = {
		.buffers = &tx_buf,
		.count = 1,
	};

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);
	ret = spi_write(spi_dev, &spi_cfg, &tx);
	gpio_out(&cs, 0);

	return ret;
}

static int write_buffer_command(uint8_t command, const uint8_t *data, size_t len)
{
	int ret;

	if (data == NULL) {
		return -EINVAL;
	}

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	return write_data_buffer(data, len);
}

static int write_solid_command(uint8_t command, uint8_t value, size_t len)
{
	int ret;
	uint8_t chunk[EPD_SOLID_CHUNK_SIZE];

	memset(chunk, value, sizeof(chunk));

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);

	while (len > 0) {
		size_t chunk_len = MIN(len, sizeof(chunk));
		const struct spi_buf tx_buf = {
			.buf = chunk,
			.len = chunk_len,
		};
		const struct spi_buf_set tx = {
			.buffers = &tx_buf,
			.count = 1,
		};

		ret = spi_write(spi_dev, &spi_cfg, &tx);
		if (ret != 0) {
			gpio_out(&cs, 0);
			return ret;
		}
		len -= chunk_len;
	}

	gpio_out(&cs, 0);

	return 0;
}

static int write_command_data(uint8_t command, const uint8_t *data, size_t len)
{
	int ret = write_command(command);

	if (ret != 0) {
		return ret;
	}

	return write_data_buffer(data, len);
}

static int write_padded_command_data(uint8_t command, const uint8_t *data,
				     size_t len, size_t padded_len)
{
	int ret;
	uint8_t padded[UC8179_LUT_BYTES] = {0};

	if (data == NULL || len > padded_len || padded_len > sizeof(padded)) {
		return -EINVAL;
	}

	memcpy(padded, data, len);

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	return write_data_buffer(padded, padded_len);
}

static int wait_while_busy(const char *operation, k_timeout_t timeout)
{
	int64_t start = k_uptime_get();
	int64_t deadline = k_uptime_get() + k_ticks_to_ms_floor64(timeout.ticks);

	while (gpio_pin_get_dt(&busy) > 0) {
		if (k_uptime_get() > deadline) {
			LOG_ERR("%s timed out waiting for ePaper BUSY after %lld ms",
				operation, k_uptime_get() - start);
			return -ETIMEDOUT;
		}
		k_sleep(K_MSEC(10));
	}

	LOG_INF("%s BUSY wait: %lld ms", operation, k_uptime_get() - start);

	return 0;
}

static int reset_panel(void)
{
	gpio_out(&reset, 0);
	k_sleep(K_MSEC(10));
	gpio_out(&reset, 1);
	k_sleep(K_MSEC(10));
	gpio_out(&reset, 0);
	k_sleep(K_MSEC(10));

	return wait_while_busy("reset", EPD_RESET_TIMEOUT);
}

static int configure_bus(void)
{
	if (bus_configured) {
		return 0;
	}

	if (!device_is_ready(spi_dev)) {
		LOG_ERR("SPI device is not ready");
		return -ENODEV;
	}

	if (!gpio_is_ready_dt(&cs) || !gpio_is_ready_dt(&dc) ||
	    !gpio_is_ready_dt(&reset) || !gpio_is_ready_dt(&busy)) {
		LOG_ERR("One or more GPIO devices are not ready");
		return -ENODEV;
	}

	gpio_pin_configure_dt(&cs, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&dc, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&reset, GPIO_OUTPUT_INACTIVE);
	gpio_pin_configure_dt(&busy, GPIO_INPUT);
	bus_configured = true;

	return 0;
}

static int power_on(void)
{
	int ret = write_command(UC8179_CMD_POWER_ON);

	if (ret != 0) {
		return ret;
	}

	ret = wait_while_busy("power on", EPD_POWER_ON_TIMEOUT);
	if (ret == 0) {
		driver_state = EPAPER_UC8179_STATE_READY;
	}

	return ret;
}

static int write_panel_setting(void)
{
	int ret = write_command(UC8179_CMD_PANEL_SETTING);

	if (ret != 0) {
		return ret;
	}

	return write_data(UC8179_PANEL_FULL);
}

static int write_resolution(void)
{
	int ret = write_command(UC8179_CMD_RESOLUTION);

	if (ret != 0) {
		return ret;
	}

	ret = write_data(EPAPER_UC8179_WIDTH >> 8);
	ret |= write_data(EPAPER_UC8179_WIDTH & 0xff);
	ret |= write_data(EPAPER_UC8179_HEIGHT >> 8);
	ret |= write_data(EPAPER_UC8179_HEIGHT & 0xff);

	return ret;
}

static int write_base_init_sequence(void)
{
	int ret;

	ret = write_panel_setting();
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_POWER_SETTING);
	ret |= write_data(0x07);
	ret |= write_data(0x07);
	ret |= write_data(0x3f);
	ret |= write_data(0x3f);
	ret |= write_data(0x09);

	ret |= write_command(UC8179_CMD_BOOSTER_SOFT_START);
	ret |= write_data(0x17);
	ret |= write_data(0x17);
	ret |= write_data(0x28);
	ret |= write_data(0x17);

	ret |= write_resolution();

	ret |= write_command(UC8179_CMD_DUSPI);
	ret |= write_data(0x00);

	ret |= write_command(UC8179_CMD_VCOM_DATA_INTERVAL);
	ret |= write_data(0x29);
	ret |= write_data(0x07);

	ret |= write_command(UC8179_CMD_TCON_SETTING);
	ret |= write_data(0x22);

	ret |= write_command(UC8179_CMD_POWER_SAVING);
	ret |= write_data(0x22);

	return ret;
}

static int write_fast_luts(void)
{
	int ret;

	ret = write_command_data(UC8179_CMD_LUT_VCOM, lut_vcom, sizeof(lut_vcom));
	ret |= write_command_data(UC8179_CMD_LUT_WW, lut_ww, sizeof(lut_ww));
	ret |= write_command_data(UC8179_CMD_LUT_KW, lut_kw, sizeof(lut_kw));
	ret |= write_command_data(UC8179_CMD_LUT_WK, lut_wk, sizeof(lut_wk));
	ret |= write_command_data(UC8179_CMD_LUT_KK, lut_kk, sizeof(lut_kk));

	return ret;
}

static int write_gray_luts(void)
{
	int ret;

	ret = write_command_data(UC8179_CMD_LUT_VCOM, lut_vcom_gray, sizeof(lut_vcom_gray));
	ret |= write_command_data(UC8179_CMD_LUT_WW, lut_ww_gray, sizeof(lut_ww_gray));
	ret |= write_command_data(UC8179_CMD_LUT_KW, lut_kw_gray, sizeof(lut_kw_gray));
	ret |= write_command_data(UC8179_CMD_LUT_WK, lut_wk_gray, sizeof(lut_wk_gray));
	ret |= write_command_data(UC8179_CMD_LUT_KK, lut_kk_gray, sizeof(lut_kk_gray));

	return ret;
}

static int write_partial_luts(void)
{
	int ret;

	ret = write_padded_command_data(UC8179_CMD_LUT_VCOM, lut_partial_vcom,
					sizeof(lut_partial_vcom), UC8179_LUT_BYTES);
	ret |= write_padded_command_data(UC8179_CMD_LUT_WW, lut_partial_ww,
					 sizeof(lut_partial_ww), UC8179_LUT_BYTES);
	ret |= write_padded_command_data(UC8179_CMD_LUT_KW, lut_partial_kw,
					 sizeof(lut_partial_kw), UC8179_LUT_BYTES);
	ret |= write_padded_command_data(UC8179_CMD_LUT_WK, lut_partial_wk,
					 sizeof(lut_partial_wk), UC8179_LUT_BYTES);
	ret |= write_padded_command_data(UC8179_CMD_LUT_KK, lut_partial_kk,
					 sizeof(lut_partial_kk), UC8179_LUT_BYTES);
	ret |= write_padded_command_data(UC8179_CMD_LUT_BD, lut_partial_bd,
					 sizeof(lut_partial_bd), UC8179_LUT_BYTES);

	return ret;
}

static int write_partial_lut_init_sequence(void)
{
	int ret = write_base_init_sequence();

	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_PANEL_SETTING);
	ret |= write_data(UC8179_PANEL_FAST_LUT);

	ret |= write_command(UC8179_CMD_VCOM_DC);
	ret |= write_data(0x30);

	ret |= write_command(UC8179_CMD_VCOM_DATA_INTERVAL);
	ret |= write_data(0x39);
	ret |= write_data(0x07);

	ret |= write_partial_luts();

	return ret;
}

static int write_fast_init_sequence(void)
{
	int ret;

	ret = write_command(UC8179_CMD_POWER_SETTING);
	ret |= write_data(0x07);
	ret |= write_data(0x17);
	ret |= write_data(0x3f);
	ret |= write_data(0x3f);
	ret |= write_data(0x09);

	ret |= write_command(UC8179_CMD_PLL_CONTROL);
	ret |= write_data(0x06);

	ret |= write_command(UC8179_CMD_VCOM_DC);
	ret |= write_data(0x16);

	ret |= write_command(UC8179_CMD_BOOSTER_SOFT_START);
	ret |= write_data(0x17);
	ret |= write_data(0x17);
	ret |= write_data(0x28);
	ret |= write_data(0x17);

	ret |= write_command(UC8179_CMD_PANEL_SETTING);
	ret |= write_data(UC8179_PANEL_FAST_LUT);

	ret |= write_resolution();

	ret |= write_command(UC8179_CMD_VCOM_DATA_INTERVAL);
	ret |= write_data(0x10);
	ret |= write_data(0x07);

	ret |= write_fast_luts();

	return ret;
}

static int write_gray4_init_sequence(void)
{
	int ret;

	ret = write_command(UC8179_CMD_POWER_SETTING);
	ret |= write_data(0x07);
	ret |= write_data(0x17);
	ret |= write_data(0x3f);
	ret |= write_data(0x3f);
	ret |= write_data(0x07);

	ret |= write_command(UC8179_CMD_PLL_CONTROL);
	ret |= write_data(0x06);

	ret |= write_command(UC8179_CMD_VCOM_DC);
	ret |= write_data(0x12);

	ret |= write_command(UC8179_CMD_BOOSTER_SOFT_START);
	ret |= write_data(0x27);
	ret |= write_data(0x27);
	ret |= write_data(0x28);
	ret |= write_data(0x17);

	ret |= write_command(UC8179_CMD_PANEL_SETTING);
	ret |= write_data(UC8179_PANEL_FAST_LUT);

	ret |= write_command(UC8179_CMD_POWER_SAVING);
	ret |= write_data(0x88);

	ret |= write_command(UC8179_CMD_VCOM_DATA_INTERVAL);
	ret |= write_data(0x10);
	ret |= write_data(0x07);

	ret |= write_command(UC8179_CMD_DUSPI2);
	ret |= write_data(0x00);

	ret |= write_resolution();

	ret |= write_gray_luts();

	return ret;
}

static int init_with_mode(enum epaper_uc8179_refresh_mode mode)
{
	int ret = configure_bus();

	if (ret != 0) {
		return ret;
	}

	ret = reset_panel();
	if (ret != 0) {
		driver_state = EPAPER_UC8179_STATE_OFF;
		return ret;
	}

	if (mode == EPAPER_UC8179_REFRESH_FAST) {
		ret = write_fast_init_sequence();
	} else if (mode == EPAPER_UC8179_REFRESH_PARTIAL_LUT) {
		ret = write_partial_lut_init_sequence();
	} else if (mode == EPAPER_UC8179_REFRESH_GRAY4) {
		ret = write_gray4_init_sequence();
	} else {
		ret = write_base_init_sequence();
	}

	if (ret != 0) {
		driver_state = EPAPER_UC8179_STATE_OFF;
		return ret;
	}

	refresh_mode = mode;

	return power_on();
}

static int ensure_ready(void)
{
	if (driver_state == EPAPER_UC8179_STATE_READY) {
		return 0;
	}

	return epaper_uc8179_wake();
}

static int force_temperature(uint8_t temperature)
{
	int ret = write_command(UC8179_CMD_CASCADE_SETTING);

	if (ret != 0) {
		return ret;
	}

	ret = write_data(0x02);
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_FORCE_TEMPERATURE);
	if (ret != 0) {
		return ret;
	}

	return write_data(temperature);
}

static int use_internal_temperature_sensor(void)
{
	int ret = write_command(UC8179_CMD_CASCADE_SETTING);

	if (ret != 0) {
		return ret;
	}

	ret = write_data(0x00);
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_TEMPERATURE_SENSOR_ENABLE);
	if (ret != 0) {
		return ret;
	}

	return write_data(0x00);
}

static int set_partial_ram_area(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	uint16_t xe = (x + w - 1U) | 0x0007U;
	uint16_t ye = y + h - 1U;
	int ret;

	x &= 0xfff8U;

	ret = write_command(UC8179_CMD_PARTIAL_WINDOW);
	ret |= write_data(x >> 8);
	ret |= write_data(x & 0xff);
	ret |= write_data(xe >> 8);
	ret |= write_data(xe & 0xff);
	ret |= write_data(y >> 8);
	ret |= write_data(y & 0xff);
	ret |= write_data(ye >> 8);
	ret |= write_data(ye & 0xff);
	ret |= write_data(0x01);

	return ret;
}

static int clip_and_align_window(uint16_t *x, uint16_t *y, uint16_t *w, uint16_t *h)
{
	uint16_t x0;
	uint16_t x1;

	if (*x >= EPAPER_UC8179_WIDTH || *y >= EPAPER_UC8179_HEIGHT || *w == 0 || *h == 0) {
		return -EINVAL;
	}

	if (*x + *w > EPAPER_UC8179_WIDTH) {
		*w = EPAPER_UC8179_WIDTH - *x;
	}
	if (*y + *h > EPAPER_UC8179_HEIGHT) {
		*h = EPAPER_UC8179_HEIGHT - *y;
	}

	x0 = *x & ~(EPD_PARTIAL_ALIGN_PIXELS - 1U);
	x1 = ROUND_UP(*x + *w, EPD_PARTIAL_ALIGN_PIXELS);
	if (x1 > EPAPER_UC8179_WIDTH) {
		x1 = EPAPER_UC8179_WIDTH;
	}

	*x = x0;
	*w = x1 - x0;

	return (*w == 0 || *h == 0) ? -EINVAL : 0;
}

static int begin_partial_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	int ret = write_command(UC8179_CMD_PARTIAL_IN);

	if (ret != 0) {
		return ret;
	}

	return set_partial_ram_area(x, y, w, h);
}

static int end_partial_window(void)
{
	refresh_mode = EPAPER_UC8179_REFRESH_PARTIAL;

	return write_command(UC8179_CMD_PARTIAL_OUT);
}

static int write_window_from_full_framebuffer(uint8_t command, uint16_t x, uint16_t y,
					      uint16_t w, uint16_t h,
					      const uint8_t *framebuffer)
{
	int ret;
	const size_t full_stride = EPAPER_UC8179_WIDTH / 8U;
	const size_t window_stride = w / 8U;
	const size_t x_byte = x / 8U;

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);

	for (uint16_t row = 0; row < h; row++) {
		const uint8_t *row_data = framebuffer + ((size_t)y + row) * full_stride + x_byte;
		const struct spi_buf tx_buf = {
			.buf = (void *)row_data,
			.len = window_stride,
		};
		const struct spi_buf_set tx = {
			.buffers = &tx_buf,
			.count = 1,
		};

		ret = spi_write(spi_dev, &spi_cfg, &tx);
		if (ret != 0) {
			gpio_out(&cs, 0);
			return ret;
		}
	}

	gpio_out(&cs, 0);

	return 0;
}

static uint8_t gray4_pixel(const uint8_t *framebuffer, size_t pixel)
{
	uint8_t packed = framebuffer[pixel / UC8179_GRAY4_PIXELS_PER_BYTE];

	if ((pixel % UC8179_GRAY4_PIXELS_PER_BYTE) == 0U) {
		return (packed >> 4) & 0x03U;
	}

	return packed & 0x03U;
}

static uint8_t pack_gray4_plane_byte(const uint8_t *framebuffer, size_t byte_index,
				     uint8_t bit_shift)
{
	size_t pixel = byte_index * UC8179_GRAY4_PIXELS_PER_OUTPUT_BYTE;
	uint8_t out = 0U;

	for (uint8_t bit = 0U; bit < UC8179_GRAY4_PIXELS_PER_OUTPUT_BYTE; bit++) {
		uint8_t gray = gray4_pixel(framebuffer, pixel + bit);

		out |= ((gray >> bit_shift) & 0x01U) << (7U - bit);
	}

	return out;
}

static int write_gray4_plane_command(uint8_t command, const uint8_t *framebuffer,
				     uint8_t bit_shift)
{
	int ret;
	uint8_t chunk[EPD_SOLID_CHUNK_SIZE];
	size_t written = 0U;

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);

	while (written < EPAPER_UC8179_BUFFER_SIZE) {
		size_t chunk_len = MIN(sizeof(chunk), EPAPER_UC8179_BUFFER_SIZE - written);

		for (size_t i = 0; i < chunk_len; i++) {
			chunk[i] = pack_gray4_plane_byte(framebuffer, written + i, bit_shift);
		}

		const struct spi_buf tx_buf = {
			.buf = chunk,
			.len = chunk_len,
		};
		const struct spi_buf_set tx = {
			.buffers = &tx_buf,
			.count = 1,
		};

		ret = spi_write(spi_dev, &spi_cfg, &tx);
		if (ret != 0) {
			gpio_out(&cs, 0);
			return ret;
		}
		written += chunk_len;
	}

	gpio_out(&cs, 0);

	return 0;
}

static uint8_t pack_gray4_mono_plane_byte(uint8_t mono_byte, uint8_t black_gray,
					  uint8_t white_gray, uint8_t bit_shift)
{
	uint8_t out = 0U;

	for (uint8_t bit = 0U; bit < 8U; bit++) {
		uint8_t mask = BIT(7U - bit);
		uint8_t gray = (mono_byte & mask) != 0U ? white_gray : black_gray;

		out |= ((gray >> bit_shift) & 0x01U) << (7U - bit);
	}

	return out;
}

static int write_gray4_mono_plane_command(uint8_t command, const uint8_t *framebuffer,
					  uint8_t black_gray, uint8_t white_gray,
					  uint8_t bit_shift)
{
	int ret;
	uint8_t chunk[EPD_SOLID_CHUNK_SIZE];
	size_t written = 0U;

	ret = write_command(command);
	if (ret != 0) {
		return ret;
	}

	gpio_out(&dc, 1);
	gpio_out(&cs, 1);

	while (written < EPAPER_UC8179_BUFFER_SIZE) {
		size_t chunk_len = MIN(sizeof(chunk), EPAPER_UC8179_BUFFER_SIZE - written);

		for (size_t i = 0; i < chunk_len; i++) {
			chunk[i] = pack_gray4_mono_plane_byte(framebuffer[written + i],
							      black_gray, white_gray,
							      bit_shift);
		}

		const struct spi_buf tx_buf = {
			.buf = chunk,
			.len = chunk_len,
		};
		const struct spi_buf_set tx = {
			.buffers = &tx_buf,
			.count = 1,
		};

		ret = spi_write(spi_dev, &spi_cfg, &tx);
		if (ret != 0) {
			gpio_out(&cs, 0);
			return ret;
		}
		written += chunk_len;
	}

	gpio_out(&cs, 0);

	return 0;
}

int epaper_uc8179_init(void)
{
	return init_with_mode(EPAPER_UC8179_REFRESH_FULL);
}

int epaper_uc8179_init_fast(void)
{
	return init_with_mode(EPAPER_UC8179_REFRESH_FAST);
}

int epaper_uc8179_init_gray4(void)
{
	return init_with_mode(EPAPER_UC8179_REFRESH_GRAY4);
}

int epaper_uc8179_wake(void)
{
	if (refresh_mode == EPAPER_UC8179_REFRESH_FAST ||
	    refresh_mode == EPAPER_UC8179_REFRESH_PARTIAL_LUT ||
	    refresh_mode == EPAPER_UC8179_REFRESH_GRAY4) {
		return init_with_mode(refresh_mode);
	}

	return init_with_mode(EPAPER_UC8179_REFRESH_FULL);
}

enum epaper_uc8179_state epaper_uc8179_get_state(void)
{
	return driver_state;
}

int epaper_uc8179_set_refresh_mode(enum epaper_uc8179_refresh_mode mode)
{
	if (mode != EPAPER_UC8179_REFRESH_FULL &&
	    mode != EPAPER_UC8179_REFRESH_FAST &&
	    mode != EPAPER_UC8179_REFRESH_PARTIAL &&
	    mode != EPAPER_UC8179_REFRESH_PARTIAL_LUT &&
	    mode != EPAPER_UC8179_REFRESH_GRAY4) {
		return -EINVAL;
	}

	if (mode == EPAPER_UC8179_REFRESH_PARTIAL) {
		refresh_mode = mode;
		return ensure_ready();
	}

	return init_with_mode(mode);
}

enum epaper_uc8179_refresh_mode epaper_uc8179_get_refresh_mode(void)
{
	return refresh_mode;
}

bool epaper_uc8179_is_busy(void)
{
	if (!bus_configured) {
		return false;
	}

	return gpio_pin_get_dt(&busy) > 0;
}

int epaper_uc8179_set_temperature(int8_t celsius)
{
	int ret = ensure_ready();

	if (ret != 0) {
		return ret;
	}

	return force_temperature((uint8_t)celsius);
}

int epaper_uc8179_write_previous(const uint8_t *framebuffer, size_t len)
{
	int ret = ensure_ready();

	if (ret != 0) {
		return ret;
	}

	if (len != EPAPER_UC8179_BUFFER_SIZE) {
		return -EINVAL;
	}

	return write_buffer_command(UC8179_CMD_DATA_START_PREVIOUS, framebuffer, len);
}

int epaper_uc8179_write_current(const uint8_t *framebuffer, size_t len)
{
	int ret = ensure_ready();

	if (ret != 0) {
		return ret;
	}

	if (len != EPAPER_UC8179_BUFFER_SIZE) {
		return -EINVAL;
	}

	return write_buffer_command(UC8179_CMD_DATA_START_CURRENT, framebuffer, len);
}

int epaper_uc8179_write_framebuffer(const uint8_t *framebuffer, size_t len)
{
	int ret;

	if (len != EPAPER_UC8179_BUFFER_SIZE) {
		return -EINVAL;
	}

	ret = epaper_uc8179_write_previous(framebuffer, len);
	if (ret != 0) {
		return ret;
	}

	return epaper_uc8179_write_current(framebuffer, len);
}

int epaper_uc8179_write_gray4_framebuffer(const uint8_t *framebuffer, size_t len)
{
	int ret;

	if (framebuffer == NULL || len != EPAPER_UC8179_GRAY4_BUFFER_SIZE) {
		return -EINVAL;
	}

	if (refresh_mode != EPAPER_UC8179_REFRESH_GRAY4) {
		ret = epaper_uc8179_init_gray4();
	} else {
		ret = ensure_ready();
	}
	if (ret != 0) {
		return ret;
	}

	ret = write_gray4_plane_command(UC8179_CMD_DATA_START_PREVIOUS, framebuffer, 0U);
	if (ret != 0) {
		return ret;
	}

	return write_gray4_plane_command(UC8179_CMD_DATA_START_CURRENT, framebuffer, 1U);
}

int epaper_uc8179_draw_gray4_framebuffer(const uint8_t *framebuffer, size_t len)
{
	int ret = epaper_uc8179_write_gray4_framebuffer(framebuffer, len);

	if (ret != 0) {
		return ret;
	}

	return epaper_uc8179_refresh();
}

int epaper_uc8179_draw_gray4_from_mono_framebuffer(const uint8_t *framebuffer,
						   size_t len,
						   uint8_t black_gray,
						   uint8_t white_gray)
{
	int ret;

	if (framebuffer == NULL || len != EPAPER_UC8179_BUFFER_SIZE ||
	    black_gray > 3U || white_gray > 3U) {
		return -EINVAL;
	}

	if (refresh_mode != EPAPER_UC8179_REFRESH_GRAY4) {
		ret = epaper_uc8179_init_gray4();
	} else {
		ret = ensure_ready();
	}
	if (ret != 0) {
		return ret;
	}

	ret = write_gray4_mono_plane_command(UC8179_CMD_DATA_START_PREVIOUS, framebuffer,
					     black_gray, white_gray, 0U);
	if (ret != 0) {
		return ret;
	}

	ret = write_gray4_mono_plane_command(UC8179_CMD_DATA_START_CURRENT, framebuffer,
					     black_gray, white_gray, 1U);
	if (ret != 0) {
		return ret;
	}

	return epaper_uc8179_refresh();
}

int epaper_uc8179_write_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			       const uint8_t *buffer, size_t len)
{
	int ret;
	size_t expected_len;

	if ((x % EPD_PARTIAL_ALIGN_PIXELS) != 0 || (w % EPD_PARTIAL_ALIGN_PIXELS) != 0) {
		return -EINVAL;
	}
	if (x >= EPAPER_UC8179_WIDTH || y >= EPAPER_UC8179_HEIGHT || w == 0 || h == 0) {
		return -EINVAL;
	}
	if (x + w > EPAPER_UC8179_WIDTH || y + h > EPAPER_UC8179_HEIGHT) {
		return -EINVAL;
	}

	expected_len = (size_t)w * h / 8U;
	if (len != expected_len) {
		return -EINVAL;
	}

	ret = ensure_ready();
	if (ret != 0) {
		return ret;
	}

	ret = begin_partial_window(x, y, w, h);
	if (ret != 0) {
		return ret;
	}

	ret = write_buffer_command(UC8179_CMD_DATA_START_CURRENT, buffer, len);
	if (ret != 0) {
		return ret;
	}

	return end_partial_window();
}

int epaper_uc8179_write_window_from_framebuffer(uint16_t x, uint16_t y,
						uint16_t w, uint16_t h,
						const uint8_t *framebuffer,
						size_t len)
{
	int ret;

	if (framebuffer == NULL || len != EPAPER_UC8179_BUFFER_SIZE) {
		return -EINVAL;
	}

	ret = clip_and_align_window(&x, &y, &w, &h);
	if (ret != 0) {
		return ret;
	}

	ret = ensure_ready();
	if (ret != 0) {
		return ret;
	}

	ret = begin_partial_window(x, y, w, h);
	if (ret != 0) {
		return ret;
	}

	ret = write_window_from_full_framebuffer(UC8179_CMD_DATA_START_CURRENT, x, y, w, h,
						framebuffer);
	if (ret != 0) {
		return ret;
	}

	return end_partial_window();
}

int epaper_uc8179_draw_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			      const uint8_t *buffer, size_t len)
{
	int ret = epaper_uc8179_write_window(x, y, w, h, buffer, len);

	if (ret != 0) {
		return ret;
	}

	return epaper_uc8179_refresh_window(x, y, w, h);
}

int epaper_uc8179_draw_window_from_framebuffer(uint16_t x, uint16_t y,
					       uint16_t w, uint16_t h,
					       const uint8_t *framebuffer,
					       size_t len)
{
	int ret = epaper_uc8179_write_window_from_framebuffer(x, y, w, h, framebuffer, len);

	if (ret != 0) {
		return ret;
	}

	return epaper_uc8179_refresh_window(x, y, w, h);
}

int epaper_uc8179_write_solid(uint8_t value)
{
	int ret = ensure_ready();

	if (ret != 0) {
		return ret;
	}

	ret = write_solid_command(UC8179_CMD_DATA_START_PREVIOUS, value, EPAPER_UC8179_BUFFER_SIZE);
	if (ret != 0) {
		return ret;
	}

	return write_solid_command(UC8179_CMD_DATA_START_CURRENT, value, EPAPER_UC8179_BUFFER_SIZE);
}

int epaper_uc8179_clear(bool white, bool refresh)
{
	int ret = epaper_uc8179_write_solid(white ? 0xff : 0x00);

	if (ret != 0 || !refresh) {
		return ret;
	}

	return epaper_uc8179_refresh();
}

int epaper_uc8179_refresh(void)
{
	int ret = ensure_ready();

	if (ret != 0) {
		return ret;
	}

	if (refresh_mode == EPAPER_UC8179_REFRESH_FULL) {
		ret = use_internal_temperature_sensor();
	} else if (refresh_mode == EPAPER_UC8179_REFRESH_FAST ||
		   refresh_mode == EPAPER_UC8179_REFRESH_PARTIAL) {
		ret = force_temperature(0x5a);
	} else {
		ret = 0;
	}
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_DISPLAY_REFRESH);
	if (ret != 0) {
		return ret;
	}

	return wait_while_busy("refresh", EPD_REFRESH_TIMEOUT);
}

int epaper_uc8179_refresh_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
	int ret = clip_and_align_window(&x, &y, &w, &h);

	if (ret != 0) {
		return ret;
	}

	ret = ensure_ready();
	if (ret != 0) {
		return ret;
	}

	if (refresh_mode == EPAPER_UC8179_REFRESH_PARTIAL) {
		ret = force_temperature(0x6e);
		if (ret != 0) {
			return ret;
		}
	}

	ret = begin_partial_window(x, y, w, h);
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_DISPLAY_REFRESH);
	if (ret != 0) {
		return ret;
	}

	ret = wait_while_busy("partial refresh", EPD_PARTIAL_REFRESH_TIMEOUT);
	if (ret != 0) {
		return ret;
	}

	return end_partial_window();
}

int epaper_uc8179_power_off(void)
{
	int ret;

	if (driver_state == EPAPER_UC8179_STATE_OFF) {
		return 0;
	}

	ret = ensure_ready();
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_POWER_OFF);
	if (ret != 0) {
		return ret;
	}

	ret = wait_while_busy("power off", EPD_POWER_OFF_TIMEOUT);
	if (ret == 0) {
		driver_state = EPAPER_UC8179_STATE_OFF;
	}

	return ret;
}

int epaper_uc8179_deep_sleep(void)
{
	int ret;

	if (driver_state == EPAPER_UC8179_STATE_SLEEPING) {
		return 0;
	}

	ret = ensure_ready();
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_VCOM_DATA_INTERVAL);
	ret |= write_data(0xf7);
	if (ret != 0) {
		return ret;
	}

	ret = epaper_uc8179_power_off();
	if (ret != 0) {
		return ret;
	}

	ret = write_command(UC8179_CMD_DEEP_SLEEP);
	if (ret != 0) {
		return ret;
	}

	ret = write_data(UC8179_SLEEP_CHECK_CODE);
	if (ret == 0) {
		driver_state = EPAPER_UC8179_STATE_SLEEPING;
	}

	return ret;
}

int epaper_uc8179_sleep(void)
{
	return epaper_uc8179_deep_sleep();
}
