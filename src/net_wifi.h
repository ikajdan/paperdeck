#ifndef NET_WIFI_H
#define NET_WIFI_H

#include <stdbool.h>
#include <zephyr/kernel.h>

int paperdeck_wifi_connect(const char *ssid, const char *psk, k_timeout_t timeout);
int paperdeck_wifi_disconnect(k_timeout_t timeout);
bool paperdeck_wifi_is_ready(void);

#endif
