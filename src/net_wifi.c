#include "net_wifi.h"

#include <errno.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/dhcpv4.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_mgmt.h>

LOG_MODULE_REGISTER(paperdeck_wifi, LOG_LEVEL_INF);

#define WIFI_EVENTS (NET_EVENT_WIFI_CONNECT_RESULT | NET_EVENT_WIFI_DISCONNECT_RESULT)

static struct net_mgmt_event_callback wifi_cb;
static struct net_mgmt_event_callback ipv4_cb;
static K_SEM_DEFINE(connect_sem, 0, 1);
static K_SEM_DEFINE(ipv4_sem, 0, 1);
static K_SEM_DEFINE(disconnect_sem, 0, 1);

static bool callbacks_ready;
static bool connected;
static bool ipv4_ready;
static int connect_status;

static void wifi_event_handler(struct net_mgmt_event_callback *cb,
			       uint64_t mgmt_event, struct net_if *iface)
{
	ARG_UNUSED(iface);

	if (mgmt_event == NET_EVENT_WIFI_CONNECT_RESULT) {
		const struct wifi_status *status = cb->info;

		connect_status = status != NULL ? status->status : -EIO;
		connected = connect_status == 0;

		if (connected) {
			LOG_INF("Wi-Fi associated");
		} else {
			LOG_ERR("Wi-Fi association failed: %d", connect_status);
		}

		k_sem_give(&connect_sem);
		return;
	}

	if (mgmt_event == NET_EVENT_WIFI_DISCONNECT_RESULT) {
		LOG_INF("Wi-Fi disconnected");
		connected = false;
		ipv4_ready = false;
		k_sem_give(&disconnect_sem);
	}
}

static void ipv4_event_handler(struct net_mgmt_event_callback *cb,
			       uint64_t mgmt_event, struct net_if *iface)
{
	ARG_UNUSED(cb);

	if (mgmt_event != NET_EVENT_IPV4_ADDR_ADD) {
		return;
	}

	for (int i = 0; i < NET_IF_MAX_IPV4_ADDR; i++) {
		struct net_if_addr_ipv4 *addr = &iface->config.ip.ipv4->unicast[i];
		char buf[NET_IPV4_ADDR_LEN];

		if (!addr->ipv4.is_used) {
			continue;
		}

		LOG_INF("IPv4 address: %s",
			net_addr_ntop(AF_INET, &addr->ipv4.address.in_addr, buf, sizeof(buf)));
		ipv4_ready = true;
		k_sem_give(&ipv4_sem);
		return;
	}
}

static void init_callbacks(void)
{
	if (callbacks_ready) {
		return;
	}

	net_mgmt_init_event_callback(&wifi_cb, wifi_event_handler, WIFI_EVENTS);
	net_mgmt_add_event_callback(&wifi_cb);

	net_mgmt_init_event_callback(&ipv4_cb, ipv4_event_handler, NET_EVENT_IPV4_ADDR_ADD);
	net_mgmt_add_event_callback(&ipv4_cb);

	callbacks_ready = true;
}

bool paperdeck_wifi_is_ready(void)
{
	return connected && ipv4_ready;
}

int paperdeck_wifi_connect(const char *ssid, const char *psk, k_timeout_t timeout)
{
	struct net_if *iface = net_if_get_default();
	struct wifi_connect_req_params params = {0};
	int ret;

	if (ssid == NULL || ssid[0] == '\0') {
		LOG_WRN("Wi-Fi SSID is empty; skipping connection");
		return -ENOMSG;
	}

	if (iface == NULL) {
		LOG_ERR("No default network interface");
		return -ENODEV;
	}

	init_callbacks();

	connected = false;
	ipv4_ready = false;
	connect_status = -ETIMEDOUT;
	k_sem_reset(&connect_sem);
	k_sem_reset(&ipv4_sem);

	params.ssid = ssid;
	params.ssid_length = strlen(ssid);
	params.psk = psk;
	params.psk_length = psk != NULL ? strlen(psk) : 0;
	params.channel = WIFI_CHANNEL_ANY;
	params.band = WIFI_FREQ_BAND_UNKNOWN;
	params.mfp = WIFI_MFP_OPTIONAL;
	params.security = params.psk_length > 0 ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE;

	LOG_INF("Connecting to Wi-Fi SSID \"%s\"", ssid);
	ret = net_mgmt(NET_REQUEST_WIFI_CONNECT, iface, &params, sizeof(params));
	if (ret != 0) {
		LOG_ERR("Wi-Fi connect request failed: %d", ret);
		return ret;
	}

	ret = k_sem_take(&connect_sem, timeout);
	if (ret != 0) {
		LOG_ERR("Timed out waiting for Wi-Fi association");
		return ret;
	}

	if (connect_status != 0) {
		return -EIO;
	}

	net_dhcpv4_start(iface);

	ret = k_sem_take(&ipv4_sem, timeout);
	if (ret != 0) {
		LOG_ERR("Timed out waiting for DHCP IPv4 address");
		return ret;
	}

	return 0;
}

int paperdeck_wifi_disconnect(k_timeout_t timeout)
{
	struct net_if *iface = net_if_get_default();
	int ret;

	if (iface == NULL) {
		LOG_ERR("No default network interface");
		return -ENODEV;
	}

	if (!connected && !ipv4_ready) {
		return 0;
	}

	k_sem_reset(&disconnect_sem);
	net_dhcpv4_stop(iface);

	ret = net_mgmt(NET_REQUEST_WIFI_DISCONNECT, iface, NULL, 0);
	if (ret != 0) {
		LOG_ERR("Wi-Fi disconnect request failed: %d", ret);
		return ret;
	}

	ret = k_sem_take(&disconnect_sem, timeout);
	if (ret != 0) {
		LOG_WRN("Timed out waiting for Wi-Fi disconnect");
		connected = false;
		ipv4_ready = false;
	}

	return ret;
}
