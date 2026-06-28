#ifndef HTTP_FETCH_H
#define HTTP_FETCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct paperdeck_http_result {
	uint16_t status_code;
	size_t body_len;
	bool truncated;
	int transport_ret;
};

int paperdeck_http_get(const char *host, uint16_t port, const char *path,
		       char *body, size_t body_size,
		       struct paperdeck_http_result *result);
int paperdeck_http_get_with_headers(const char *host, uint16_t port, const char *path,
				    const char **headers,
				    char *body, size_t body_size,
				    struct paperdeck_http_result *result);
int paperdeck_http_post_with_headers(const char *host, uint16_t port, const char *path,
				     const char **headers, const char *payload,
				     char *body, size_t body_size,
				     struct paperdeck_http_result *result);
int paperdeck_https_get_insecure_with_headers(const char *host, uint16_t port,
					      const char *path,
					      const char **headers,
					      char *body, size_t body_size,
					      struct paperdeck_http_result *result);
int paperdeck_https_post_insecure_connect_host_with_headers(const char *connect_host,
							    const char *host,
							    uint16_t port,
							    const char *path,
							    const char **headers,
							    const char *payload,
							    char *body,
							    size_t body_size,
							    struct paperdeck_http_result *result);
int paperdeck_https_get_insecure_connect_host_with_headers(const char *connect_host,
							   const char *host,
							   uint16_t port,
							   const char *path,
							   const char **headers,
							   char *body,
							   size_t body_size,
							   struct paperdeck_http_result *result);

#endif
