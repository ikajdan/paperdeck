#include "http_fetch.h"

#include <errno.h>
#include <stdbool.h>
#include <string.h>

#include <zephyr/logging/log.h>
#include <zephyr/net/http/client.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/tls_credentials.h>
#include <zephyr/posix/sys/socket.h>
#include <zephyr/posix/netdb.h>
#include <zephyr/posix/unistd.h>

LOG_MODULE_REGISTER(paperdeck_http, LOG_LEVEL_INF);

#define HTTP_RECV_BUF_SIZE 512
#define HTTP_TIMEOUT_MS 15000

struct response_state {
	char *body;
	size_t body_size;
	size_t body_len;
	bool truncated;
	uint16_t status_code;
};

static uint8_t recv_buf[HTTP_RECV_BUF_SIZE];

static int response_cb(struct http_response *rsp, enum http_final_call final_data,
		       void *user_data)
{
	struct response_state *state = user_data;

	if (rsp->body_frag_len > 0 && state->body_size > 0) {
		size_t space = state->body_size - state->body_len - 1;
		size_t copy_len = MIN(rsp->body_frag_len, space);

		memcpy(&state->body[state->body_len], rsp->body_frag_start, copy_len);
		state->body_len += copy_len;
		state->body[state->body_len] = '\0';

		if (copy_len < rsp->body_frag_len) {
			state->truncated = true;
		}
	}

	if (final_data == HTTP_DATA_FINAL) {
		state->status_code = rsp->http_status_code;
		LOG_INF("HTTP status: %u, body bytes: %zu%s",
			state->status_code, state->body_len,
			state->truncated ? " (truncated)" : "");
	}

	return 0;
}

static int connect_to_host(const char *connect_host, const char *host,
			   uint16_t port, bool tls_insecure)
{
	struct addrinfo hints = {
		.ai_family = AF_INET,
		.ai_socktype = SOCK_STREAM,
	};
	struct addrinfo *res;
	char port_str[6];
	int sock = -1;
	int ret;

	snprintk(port_str, sizeof(port_str), "%u", port);

	ret = getaddrinfo(connect_host, port_str, &hints, &res);
	if (ret != 0) {
		LOG_ERR("DNS lookup failed for %s:%s: %d", connect_host, port_str, ret);
		return -EHOSTUNREACH;
	}
	LOG_INF("DNS lookup OK for %s:%s", connect_host, port_str);

	sock = socket(res->ai_family, res->ai_socktype,
		      tls_insecure ? IPPROTO_TLS_1_2 : res->ai_protocol);
	if (sock < 0) {
		ret = -errno;
		LOG_ERR("Socket creation failed: %d", ret);
		freeaddrinfo(res);
		return ret;
	}

	if (tls_insecure) {
		int verify = TLS_PEER_VERIFY_NONE;

		ret = setsockopt(sock, SOL_TLS, TLS_PEER_VERIFY,
				 &verify, sizeof(verify));
		if (ret < 0) {
			ret = -errno;
			LOG_ERR("TLS peer verify setup failed: %d", ret);
			freeaddrinfo(res);
			close(sock);
			return ret;
		}
		LOG_INF("TLS peer verification disabled");

		ret = setsockopt(sock, SOL_TLS, TLS_HOSTNAME, host, strlen(host));
		if (ret < 0) {
			ret = -errno;
			LOG_ERR("TLS hostname setup failed: %d", ret);
			freeaddrinfo(res);
			close(sock);
			return ret;
		}
		LOG_INF("TLS hostname set to %s", host);
	}

	ret = connect(sock, res->ai_addr, res->ai_addrlen);
	freeaddrinfo(res);
	if (ret < 0) {
		ret = -errno;
		LOG_ERR("Socket connect failed: %d", ret);
		close(sock);
		return ret;
	}
	LOG_INF("Socket connected to %s:%u%s", connect_host, port,
		tls_insecure ? " over TLS" : "");

	return sock;
}

static int paperdeck_request_with_headers(enum http_method method,
					  const char *scheme, bool tls_insecure,
					  const char *connect_host,
					  const char *host, uint16_t port,
					  const char *path, const char **headers,
					  const char *payload,
					  char *body, size_t body_size,
					  struct paperdeck_http_result *result)
{
	struct response_state state = {
		.body = body,
		.body_size = body_size,
	};
	struct http_request req = {0};
	int sock;
	int ret;

	if (connect_host == NULL || connect_host[0] == '\0' ||
	    host == NULL || host[0] == '\0' ||
	    path == NULL || path[0] == '\0') {
		return -EINVAL;
	}

	if (body != NULL && body_size > 0) {
		body[0] = '\0';
	}

	LOG_INF("HTTP %s %s://%s:%u%s via %s",
		method == HTTP_POST ? "POST" : "GET",
		scheme, host, port, path, connect_host);

	sock = connect_to_host(connect_host, host, port, tls_insecure);
	if (sock < 0) {
		if (result != NULL) {
			result->transport_ret = sock;
		}
		return sock;
	}

	req.method = method;
	req.url = path;
	req.host = host;
	req.protocol = "HTTP/1.1";
	req.header_fields = headers;
	req.payload = payload;
	req.payload_len = payload != NULL ? strlen(payload) : 0U;
	req.response = response_cb;
	req.recv_buf = recv_buf;
	req.recv_buf_len = sizeof(recv_buf);

	ret = http_client_req(sock, &req, HTTP_TIMEOUT_MS, &state);
	close(sock);

	if (result != NULL) {
		result->status_code = state.status_code;
		result->body_len = state.body_len;
		result->truncated = state.truncated;
		result->transport_ret = ret;
	}

	if (ret < 0) {
		LOG_ERR("HTTP request failed: %d", ret);
		return ret;
	}

	return 0;
}

int paperdeck_http_get_with_headers(const char *host, uint16_t port, const char *path,
				    const char **headers,
				    char *body, size_t body_size,
				    struct paperdeck_http_result *result)
{
	return paperdeck_request_with_headers(HTTP_GET, "http", false, host, host,
					      port, path, headers, NULL, body,
					      body_size, result);
}

int paperdeck_http_post_with_headers(const char *host, uint16_t port, const char *path,
				     const char **headers, const char *payload,
				     char *body, size_t body_size,
				     struct paperdeck_http_result *result)
{
	return paperdeck_request_with_headers(HTTP_POST, "http", false, host, host,
					      port, path, headers, payload, body,
					      body_size, result);
}

int paperdeck_https_get_insecure_with_headers(const char *host, uint16_t port,
					      const char *path,
					      const char **headers,
					      char *body, size_t body_size,
					      struct paperdeck_http_result *result)
{
	return paperdeck_https_get_insecure_connect_host_with_headers(host, host, port,
								     path, headers,
								     body, body_size,
								     result);
}

int paperdeck_https_get_insecure_connect_host_with_headers(const char *connect_host,
							   const char *host,
							   uint16_t port,
							   const char *path,
							   const char **headers,
							   char *body,
							   size_t body_size,
							   struct paperdeck_http_result *result)
{
	return paperdeck_request_with_headers(HTTP_GET, "https", true, connect_host,
					      host, port, path, headers, NULL,
					      body, body_size, result);
}

int paperdeck_https_post_insecure_connect_host_with_headers(const char *connect_host,
							    const char *host,
							    uint16_t port,
							    const char *path,
							    const char **headers,
							    const char *payload,
							    char *body,
							    size_t body_size,
							    struct paperdeck_http_result *result)
{
	return paperdeck_request_with_headers(HTTP_POST, "https", true,
					      connect_host, host, port, path,
					      headers, payload, body, body_size,
					      result);
}

int paperdeck_http_get(const char *host, uint16_t port, const char *path,
		       char *body, size_t body_size,
		       struct paperdeck_http_result *result)
{
	return paperdeck_http_get_with_headers(host, port, path, NULL,
					      body, body_size, result);
}
