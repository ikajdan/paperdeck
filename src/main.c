#include "app_config.h"
#include "dashboard.h"
#include "net_wifi.h"
#include "power_sleep.h"

#include <stdbool.h>
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(app, LOG_LEVEL_INF);

static bool fetch_dashboard_once(uint32_t attempt, uint32_t max_attempts)
{
	int ret;
	bool wifi_connected;

	dashboard_clear_error();
	if (max_attempts == 0U) {
		LOG_INF("Dashboard fetch attempt %u/infinite", attempt);
	} else {
		LOG_INF("Dashboard fetch attempt %u/%u", attempt, max_attempts);
	}

	ret = paperdeck_wifi_connect(PAPERDECK_WIFI_SSID, PAPERDECK_WIFI_PSK,
				     K_SECONDS(30));
	if (ret != 0) {
		LOG_WRN("Wi-Fi unavailable: %d", ret);
		dashboard_set_offline();
		wifi_connected = false;
	} else {
		wifi_connected = true;
	}

	if (wifi_connected) {
		dashboard_fetch_home_assistant();
		ret = paperdeck_wifi_disconnect(K_SECONDS(5));
		if (ret != 0) {
			LOG_WRN("Wi-Fi disconnect did not complete cleanly: %d", ret);
		}
	}

	return !dashboard_has_error();
}

int main(void)
{
	uint32_t retry_count = (uint32_t)PAPERDECK_ERROR_RETRY_COUNT;
	uint32_t max_attempts = retry_count == 0U ? 0U : 1U + retry_count;
	uint32_t retry_interval =
		MAX(1U, (uint32_t)PAPERDECK_ERROR_RETRY_INTERVAL_SECONDS);
	uint32_t sleep_seconds;

	LOG_INF("Paperdeck dashboard starting");

	for (uint32_t attempt = 1U; max_attempts == 0U || attempt <= max_attempts;
	     attempt++) {
		if (fetch_dashboard_once(attempt, max_attempts)) {
			break;
		}
		if (max_attempts == 0U || attempt < max_attempts) {
			LOG_WRN("Dashboard fetch failed; retrying in %u second(s)",
				retry_interval);
			k_sleep(K_SECONDS(retry_interval));
		}
	}

	dashboard_display();

	sleep_seconds = dashboard_sleep_seconds();
	LOG_INF("Next dashboard update in %u second(s)", sleep_seconds);
	paperdeck_deep_sleep_seconds(sleep_seconds);

	return 0;
}
