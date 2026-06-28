#include "power_sleep.h"

#include <stdint.h>

#include <esp_sleep.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(power_sleep, LOG_LEVEL_INF);

void paperdeck_deep_sleep_seconds(uint32_t sleep_seconds)
{
	uint64_t sleep_us = (uint64_t)sleep_seconds * 1000000ULL;
	esp_err_t ret;

	if (sleep_seconds == 0U) {
		sleep_seconds = 1U;
		sleep_us = 1000000ULL;
	}

	LOG_INF("Entering ESP deep sleep for %u second(s)", sleep_seconds);

	ret = esp_sleep_enable_timer_wakeup(sleep_us);
	if (ret != ESP_OK) {
		LOG_ERR("Timer wakeup setup failed: %d; falling back to idle sleep", ret);
		k_sleep(K_SECONDS(sleep_seconds));
		return;
	}

	esp_deep_sleep_start();
}
