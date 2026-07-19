#include "app_config.h"
#include "calendar_quirks.h"
#include "dashboard_private.h"
#include "http_fetch.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_DECLARE(dashboard, LOG_LEVEL_INF);

static bool ptr_before_limit(const char *ptr, const char *limit)
{
	return ptr != NULL && (limit == NULL || ptr < limit);
}

static bool append_display_text(char *out, size_t out_size, size_t *out_len,
				size_t *char_count, size_t max_chars,
				const char *text, size_t text_len)
{
	if (max_chars > 0U && *char_count >= max_chars) {
		return false;
	}

	if (*out_len + text_len < out_size) {
		memcpy(&out[*out_len], text, text_len);
		*out_len += text_len;
	}

	(*char_count)++;
	return true;
}

static void append_truncation_marker(char *out, size_t out_size, size_t *out_len)
{
	if (out_size <= ELLIPSIS_UTF8_LEN) {
		return;
	}

	while (*out_len > 0U && out[*out_len - 1U] == ' ') {
		(*out_len)--;
	}
	while (*out_len + ELLIPSIS_UTF8_LEN >= out_size) {
		(*out_len)--;
		while (*out_len > 0U && (((uint8_t)out[*out_len] & 0xc0U) == 0x80U)) {
			(*out_len)--;
		}
	}

	memcpy(&out[*out_len], ELLIPSIS_UTF8, ELLIPSIS_UTF8_LEN);
	*out_len += ELLIPSIS_UTF8_LEN;
}

static char polish_escape_ascii(const char *hex)
{
	if (strncmp(hex, "00d3", 4) == 0 || strncmp(hex, "00D3", 4) == 0) {
		return 'O';
	}
	if (strncmp(hex, "00f3", 4) == 0 || strncmp(hex, "00F3", 4) == 0) {
		return 'o';
	}
	if (strncmp(hex, "0104", 4) == 0) {
		return 'A';
	}
	if (strncmp(hex, "0105", 4) == 0) {
		return 'a';
	}
	if (strncmp(hex, "0106", 4) == 0) {
		return 'C';
	}
	if (strncmp(hex, "0107", 4) == 0) {
		return 'c';
	}
	if (strncmp(hex, "0118", 4) == 0) {
		return 'E';
	}
	if (strncmp(hex, "0119", 4) == 0) {
		return 'e';
	}
	if (strncmp(hex, "0141", 4) == 0) {
		return 'L';
	}
	if (strncmp(hex, "0142", 4) == 0) {
		return 'l';
	}
	if (strncmp(hex, "0143", 4) == 0) {
		return 'N';
	}
	if (strncmp(hex, "0144", 4) == 0) {
		return 'n';
	}
	if (strncmp(hex, "015a", 4) == 0 || strncmp(hex, "015A", 4) == 0) {
		return 'S';
	}
	if (strncmp(hex, "015b", 4) == 0 || strncmp(hex, "015B", 4) == 0) {
		return 's';
	}
	if (strncmp(hex, "0179", 4) == 0) {
		return 'Z';
	}
	if (strncmp(hex, "017a", 4) == 0 || strncmp(hex, "017A", 4) == 0) {
		return 'z';
	}
	if (strncmp(hex, "017b", 4) == 0 || strncmp(hex, "017B", 4) == 0) {
		return 'Z';
	}
	if (strncmp(hex, "017c", 4) == 0 || strncmp(hex, "017C", 4) == 0) {
		return 'z';
	}

	return '?';
}

static bool polish_utf8_ascii(const unsigned char *s, size_t *used, char *ascii)
{
	if (s[0] == 0xc3U && (s[1] == 0x93U || s[1] == 0xb3U)) {
		*used = 2U;
		*ascii = s[1] == 0x93U ? 'O' : 'o';
		return true;
	}
	if (s[0] == 0xc4U) {
		switch (s[1]) {
		case 0x84:
			*ascii = 'A';
			break;
		case 0x85:
			*ascii = 'a';
			break;
		case 0x86:
			*ascii = 'C';
			break;
		case 0x87:
			*ascii = 'c';
			break;
		case 0x98:
			*ascii = 'E';
			break;
		case 0x99:
			*ascii = 'e';
			break;
		default:
			return false;
		}
		*used = 2U;
		return true;
	}
	if (s[0] == 0xc5U) {
		switch (s[1]) {
		case 0x81:
			*ascii = 'L';
			break;
		case 0x82:
			*ascii = 'l';
			break;
		case 0x83:
			*ascii = 'N';
			break;
		case 0x84:
			*ascii = 'n';
			break;
		case 0x9a:
			*ascii = 'S';
			break;
		case 0x9b:
			*ascii = 's';
			break;
		case 0xb9:
			*ascii = 'Z';
			break;
		case 0xba:
			*ascii = 'z';
			break;
		case 0xbb:
			*ascii = 'Z';
			break;
		case 0xbc:
			*ascii = 'z';
			break;
		default:
			return false;
		}
		*used = 2U;
		return true;
	}

	return false;
}

static size_t display_char_count(const char *text, size_t text_len)
{
	size_t count = 0U;
	size_t pos = 0U;

	while (pos < text_len) {
		size_t used;
		char ascii;

		if (!polish_utf8_ascii((const unsigned char *)&text[pos], &used, &ascii)) {
			used = 1U;
		}
		pos += used;
		count++;
	}

	return count;
}

static void copy_namedays_that_fit(char *out, size_t out_size, const char *namedays,
				   size_t max_chars)
{
	const char *name_start = namedays;
	size_t out_len = 0U;
	size_t char_count = 0U;

	if (out_size == 0U) {
		return;
	}

	out[0] = '\0';
	while (*name_start != '\0') {
		const char *name_end;
		size_t name_len;
		size_t name_chars;
		size_t sep_len = out_len > 0U ? 2U : 0U;
		size_t sep_chars = sep_len;

		while (*name_start == ' ' || *name_start == ',') {
			name_start++;
		}
		if (*name_start == '\0') {
			break;
		}

		name_end = strchr(name_start, ',');
		if (name_end == NULL) {
			name_end = name_start + strlen(name_start);
		}
		while (name_end > name_start && name_end[-1] == ' ') {
			name_end--;
		}

		name_len = (size_t)(name_end - name_start);
		name_chars = display_char_count(name_start, name_len);
		if (name_len == 0U ||
		    (max_chars > 0U && char_count + sep_chars + name_chars > max_chars) ||
		    out_len + sep_len + name_len >= out_size) {
			break;
		}

		if (sep_len > 0U) {
			memcpy(&out[out_len], ", ", sep_len);
			out_len += sep_len;
			char_count += sep_chars;
		}
		memcpy(&out[out_len], name_start, name_len);
		out_len += name_len;
		char_count += name_chars;
		out[out_len] = '\0';

		name_start = *name_end == ',' ? name_end + 1 : name_end;
	}
}

static bool json_copy_string_value(const char *from, const char *key,
				   const char *limit, char *out, size_t out_size,
				   size_t max_chars)
{
	const char *pos = strstr(from, key);
	const char *value_start;
	size_t out_len = 0U;
	size_t char_count = 0U;
	bool truncated = false;

	if (!ptr_before_limit(pos, limit)) {
		return false;
	}

	value_start = strchr(pos + strlen(key), '"');
	if (!ptr_before_limit(value_start, limit)) {
		return false;
	}
	value_start++;

	while (*value_start != '\0' && *value_start != '"' &&
	       ptr_before_limit(value_start, limit)) {
		char c = '\0';
		const char *text = &c;
		size_t text_len = 1U;

		if (*value_start == '\\' && value_start[1] != '\0') {
			value_start++;
			if (*value_start == 'u' && strlen(value_start) >= 5U) {
				c = polish_escape_ascii(value_start + 1);
				value_start += 5;
			} else {
				switch (*value_start) {
				case 'n':
				case 'r':
				case 't':
					c = ' ';
					break;
				default:
					c = *value_start;
					break;
				}
				value_start++;
			}
		} else if ((uint8_t)*value_start >= 0x80U) {
			size_t used;

			if (polish_utf8_ascii((const unsigned char *)value_start, &used,
					      &c)) {
				value_start += used;
			} else {
				c = '?';
				value_start++;
			}
		} else {
			c = *value_start;
			value_start++;
		}

		if (text_len == 1U && ((uint8_t)c < 0x20U || (uint8_t)c > 0x7eU)) {
			c = ' ';
		}
		if (!append_display_text(out, out_size, &out_len, &char_count,
					 max_chars, text, text_len)) {
			truncated = true;
			break;
		}
	}

	while (out_len > 0U && out[out_len - 1U] == ' ') {
		out_len--;
	}
	if (truncated) {
		append_truncation_marker(out, out_size, &out_len);
	}
	if (out_size > 0U) {
		out[out_len] = '\0';
	}

	return out_len > 0U;
}

static bool json_copy_temperature_value(const char *from, char *out, size_t out_size)
{
	const char *pos = strstr(from, "\"temperature\"");
	const char *value_start;
	bool negative = false;
	int whole = 0;
	int first_decimal = 0;
	bool has_digit = false;

	if (out_size > 0U) {
		out[0] = '\0';
	}
	if (pos == NULL) {
		return false;
	}

	value_start = strchr(pos + strlen("\"temperature\""), ':');
	if (value_start == NULL) {
		return false;
	}
	value_start++;

	while (*value_start == ' ' || *value_start == '\t') {
		value_start++;
	}
	if (*value_start == '-') {
		negative = true;
		value_start++;
	}

	while (*value_start >= '0' && *value_start <= '9') {
		has_digit = true;
		whole = whole * 10 + (*value_start - '0');
		value_start++;
	}
	if (!has_digit) {
		return false;
	}

	if (*value_start == '.' && value_start[1] >= '0' && value_start[1] <= '9') {
		first_decimal = value_start[1] - '0';
	}
	if (first_decimal >= 5) {
		whole++;
	}
	if (negative) {
		whole = -whole;
	}

	snprintk(out, out_size, "%d °C", whole);
	return true;
}

static bool json_bool_value_is_true(const char *from, const char *key)
{
	const char *pos = strstr(from, key);
	const char *value_start;

	if (pos == NULL) {
		return false;
	}

	value_start = strchr(pos + strlen(key), ':');
	if (value_start == NULL) {
		return false;
	}
	value_start++;

	while (*value_start == ' ' || *value_start == '\t') {
		value_start++;
	}

	return strncmp(value_start, "true", strlen("true")) == 0;
}

static void uppercase_ascii(char *text)
{
	for (; *text != '\0'; text++) {
		if (*text >= 'a' && *text <= 'z') {
			*text = (char)(*text - ('a' - 'A'));
		} else if (*text == '_' || *text == '-') {
			*text = ' ';
		}
	}
}

static void format_ha_start(const char *start, char *month_name_out,
			    size_t month_name_size, char *day, size_t day_size,
			    char *time, size_t time_size)
{
	static const char *const months[] = {
		"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
		"JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
	};
	const char *time_start = strchr(start, 'T');
	int month;
	int day_num;

	if (sscanf(start, "%*d-%d-%d", &month, &day_num) == 2 &&
	    month >= 1 && month <= 12 && day_num >= 1 && day_num <= 31) {
		snprintk(month_name_out, month_name_size, "%s", months[month - 1]);
		snprintk(day, day_size, "%02d", day_num);
	} else {
		snprintk(month_name_out, month_name_size, "CAL");
		snprintk(day, day_size, "--");
	}

	if (time_start != NULL && strlen(time_start) >= 6U) {
		snprintk(time, time_size, "%.5s", time_start + 1);
	} else {
		snprintk(time, time_size, "Whole Day");
	}
}

static uint64_t calendar_start_sort_key(const char *start)
{
	int year = 9999;
	int month = 12;
	int day = 31;
	int hour = 23;
	int minute = 59;

	if (sscanf(start, "%d-%d-%dT%d:%d", &year, &month, &day, &hour, &minute) < 3 &&
	    sscanf(start, "%d-%d-%d", &year, &month, &day) < 3) {
		return UINT64_MAX;
	}

	if (hour < 0 || hour > 23) {
		hour = 0;
	}
	if (minute < 0 || minute > 59) {
		minute = 0;
	}

	return (uint64_t)year * 100000000ULL +
	       (uint64_t)month * 1000000ULL +
	       (uint64_t)day * 10000ULL +
	       (uint64_t)hour * 100ULL +
	       (uint64_t)minute;
}

static void insert_agenda_item_sorted(const char *month, const char *day,
				      const char *time, const char *title,
				      uint64_t sort_key, size_t *count)
{
	struct agenda_item item;
	size_t insert_at = *count;

	while (insert_at > 0U && sort_key < agenda[insert_at - 1U].sort_key) {
		insert_at--;
	}

	if (*count >= ARRAY_SIZE(agenda)) {
		if (insert_at >= ARRAY_SIZE(agenda)) {
			return;
		}
		for (size_t i = ARRAY_SIZE(agenda) - 1U; i > insert_at; i--) {
			agenda[i] = agenda[i - 1U];
		}
	} else {
		for (size_t i = *count; i > insert_at; i--) {
			agenda[i] = agenda[i - 1U];
		}
		(*count)++;
	}

	snprintk(item.month, sizeof(item.month), "%s", month);
	snprintk(item.day, sizeof(item.day), "%s", day);
	snprintk(item.time, sizeof(item.time), "%s", time);
	snprintk(item.title, sizeof(item.title), "%s", title);
	item.sort_key = sort_key;
	agenda[insert_at] = item;
}

static const char *weekday_for_date(int year, int month, int day)
{
	static const char *const weekdays[] = {
		"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY",
		"FRIDAY", "SATURDAY",
	};
	static const int month_offsets[] = {
		0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4,
	};

	if (month < 1 || month > 12 || day < 1 || day > 31) {
		return "---";
	}

	if (month < 3) {
		year--;
	}

	return weekdays[(year + year / 4 - year / 100 + year / 400 +
			 month_offsets[month - 1] + day) % 7];
}

static const char *month_name(int month)
{
	static const char *const months[] = {
		"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
		"JUL", "AUG", "SEP", "OCT", "NOV", "DEC",
	};

	if (month < 1 || month > 12) {
		return "---";
	}

	return months[month - 1];
}

static bool is_leap_year(int year)
{
	return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int days_in_month(int year, int month)
{
	static const int days[] = {
		31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31,
	};

	if (month < 1 || month > 12) {
		return 0;
	}
	if (month == 2 && is_leap_year(year)) {
		return 29;
	}

	return days[month - 1];
}

static void add_days(int *year, int *month, int *day, int days)
{
	while (days > 0) {
		int month_days = days_in_month(*year, *month);
		int remaining = month_days - *day;

		if (days <= remaining) {
			*day += days;
			return;
		}

		days -= remaining + 1;
		*day = 1;
		(*month)++;
		if (*month > 12) {
			*month = 1;
			(*year)++;
		}
	}
}

static bool format_iso_midnight(char *out, size_t out_size, int year, int month,
				int day)
{
	if (out_size < sizeof("0000-00-00T00:00:00.000Z") ||
	    year < 0 || year > 9999 || month < 1 || month > 12 ||
	    day < 1 || day > 31) {
		return false;
	}

	out[0] = (char)('0' + year / 1000);
	out[1] = (char)('0' + (year / 100) % 10);
	out[2] = (char)('0' + (year / 10) % 10);
	out[3] = (char)('0' + year % 10);
	out[4] = '-';
	out[5] = (char)('0' + month / 10);
	out[6] = (char)('0' + month % 10);
	out[7] = '-';
	out[8] = (char)('0' + day / 10);
	out[9] = (char)('0' + day % 10);
	memcpy(&out[10], "T00:00:00.000Z",
	       sizeof("T00:00:00.000Z"));

	return true;
}

static bool format_calendar_window(char *start, size_t start_size,
				   char *end, size_t end_size)
{
	int end_year = today_year;
	int end_month = today_month;
	int end_day = today_day;

	if (!today_date_valid || today_year < 0 || today_year > 9999 ||
	    today_month < 1 || today_month > 12 ||
	    today_day < 1 || today_day > days_in_month(today_year, today_month)) {
		return false;
	}

	add_days(&end_year, &end_month, &end_day,
		 PAPERDECK_HA_CALENDAR_LOOKAHEAD_DAYS);
	if (end_year > 9999) {
		return false;
	}

	return format_iso_midnight(start, start_size, today_year, today_month,
				   today_day) &&
	       format_iso_midnight(end, end_size, end_year, end_month, end_day);
}

static void apply_ha_date_time_state(const char *state)
{
	int year;
	int month;
	int day;
	int hour;
	int minute;

	if (sscanf(state, "%d-%d-%d, %d:%d", &year, &month, &day, &hour, &minute) == 5 ||
	    sscanf(state, "%d-%d-%dT%d:%d", &year, &month, &day, &hour, &minute) == 5) {
		today_year = year;
		today_month = month;
		today_day = day;
		today_date_valid = true;
		snprintk(today_weekday, sizeof(today_weekday), "%s",
			 weekday_for_date(year, month, day));
		snprintk(today_date, sizeof(today_date), "%02d %s", day, month_name(month));
		snprintk(today_time, sizeof(today_time), "%02d:%02d", hour, minute);
		today_seconds_until_midnight = (uint32_t)(24 * 60 - (hour * 60 + minute)) *
					       60U;
		return;
	}

	snprintk(today_date, sizeof(today_date), "%.11s", state);
	today_date_valid = false;
	today_seconds_until_midnight = 0U;
}

static const char *json_find_object_end(const char *object_start)
{
	bool in_string = false;
	bool escaped = false;
	int depth = 0;

	for (const char *cursor = object_start; *cursor != '\0'; cursor++) {
		if (escaped) {
			escaped = false;
			continue;
		}
		if (in_string && *cursor == '\\') {
			escaped = true;
			continue;
		}
		if (*cursor == '"') {
			in_string = !in_string;
			continue;
		}
		if (in_string) {
			continue;
		}
		if (*cursor == '{') {
			depth++;
		} else if (*cursor == '}') {
			depth--;
			if (depth == 0) {
				return cursor + 1;
			}
		}
	}

	return NULL;
}

static size_t parse_ha_calendar_events(char *json, const char *calendar_entity,
				       size_t count)
{
	const char *cursor = json;

	while (true) {
		const char *event_start = strchr(cursor, '{');
		const char *event_end;
		const char *start_pos;
		char start[32];
		char month[sizeof(agenda[0].month)];
		char day[sizeof(agenda[0].day)];
		char time[sizeof(agenda[0].time)];
		char summary[sizeof(agenda[0].title)];
		uint64_t sort_key;

		if (event_start == NULL) {
			break;
		}
		event_end = json_find_object_end(event_start);
		if (event_end == NULL) {
			break;
		}

		start_pos = strstr(event_start, "\"start\"");
		if (!ptr_before_limit(start_pos, event_end)) {
			cursor = event_end;
			continue;
		}

		if (!json_copy_string_value(event_start, "\"summary\"", event_end,
					    summary, sizeof(summary),
					    AGENDA_TITLE_DISPLAY_MAX)) {
			cursor = event_end;
			continue;
		}

		if (!json_copy_string_value(start_pos, "\"dateTime\"", event_end,
					    start, sizeof(start), 0U) &&
		    !json_copy_string_value(start_pos, "\"date\"", event_end,
					    start, sizeof(start), 0U)) {
			cursor = event_end;
			continue;
		}

		format_ha_start(start, month, sizeof(month), day, sizeof(day),
				time, sizeof(time));
		calendar_quirks_apply(calendar_entity, summary, sizeof(summary),
				      time, sizeof(time));
		sort_key = calendar_start_sort_key(start);
		insert_agenda_item_sorted(month, day, time, summary, sort_key, &count);
		cursor = event_end;
	}

	return count;
}

static bool next_calendar_entity(const char **cursor, char *entity, size_t entity_size)
{
	const char *start = *cursor;
	const char *end;
	size_t len;

	if (entity_size == 0U) {
		return false;
	}

	while (*start == ' ' || *start == ',') {
		start++;
	}
	if (*start == '\0') {
		*cursor = start;
		return false;
	}

	end = strchr(start, ',');
	if (end == NULL) {
		end = start + strlen(start);
	}
	while (end > start && end[-1] == ' ') {
		end--;
	}

	len = MIN((size_t)(end - start), entity_size - 1U);
	memcpy(entity, start, len);
	entity[len] = '\0';
	*cursor = *end == ',' ? end + 1 : end;

	return len > 0U;
}

static int fetch_ha_path(const char *path, char *body, size_t body_size,
			 struct paperdeck_http_result *result)
{
	char auth_header[HA_AUTH_HEADER_SIZE];
	const char *headers[] = {
		auth_header,
		"Content-Type: application/json\r\n",
		"Connection: close\r\n",
		NULL,
	};

	snprintk(auth_header, sizeof(auth_header), "Authorization: Bearer %s\r\n",
		 PAPERDECK_HA_TOKEN);

	if (PAPERDECK_HA_HTTPS) {
		return paperdeck_https_get_insecure_connect_host_with_headers(PAPERDECK_HA_HOST,
									     PAPERDECK_HA_HOST,
									     PAPERDECK_HA_PORT,
									     path, headers,
									     body, body_size,
									     result);
	}

	return paperdeck_http_get_with_headers(PAPERDECK_HA_HOST, PAPERDECK_HA_PORT,
					       path, headers, body, body_size,
					       result);
}

static int post_ha_path(const char *path, const char *payload,
			char *body, size_t body_size,
			struct paperdeck_http_result *result)
{
	char auth_header[HA_AUTH_HEADER_SIZE];
	const char *headers[] = {
		auth_header,
		"Content-Type: application/json\r\n",
		"Connection: close\r\n",
		NULL,
	};

	snprintk(auth_header, sizeof(auth_header), "Authorization: Bearer %s\r\n",
		 PAPERDECK_HA_TOKEN);

	if (PAPERDECK_HA_HTTPS) {
		return paperdeck_https_post_insecure_connect_host_with_headers(PAPERDECK_HA_HOST,
									      PAPERDECK_HA_HOST,
									      PAPERDECK_HA_PORT,
									      path, headers,
									      payload, body,
									      body_size,
									      result);
	}

	return paperdeck_http_post_with_headers(PAPERDECK_HA_HOST, PAPERDECK_HA_PORT,
						path, headers, payload, body,
						body_size, result);
}

void dashboard_fetch_calendar_events(void)
{
	struct paperdeck_http_result result = {0};
	char path[HA_PATH_BUF_SIZE];
	char start[32];
	char end[32];
	const char *entity_cursor = PAPERDECK_HA_CALENDAR_ENTITY;
	size_t parsed_count = 0U;
	size_t fetched_count = 0U;
	size_t failed_count = 0U;
	int ret;

	if (!format_calendar_window(start, sizeof(start), end, sizeof(end))) {
		LOG_WRN("HA calendar fetch skipped: current date unavailable");
		clear_agenda("UNAVAILABLE");
		return;
	}

	while (true) {
		char entity[HA_CALENDAR_ENTITY_BUF_SIZE];

		if (!next_calendar_entity(&entity_cursor, entity, sizeof(entity))) {
			break;
		}

		snprintk(path, sizeof(path), "/api/calendars/%s?start=%s&end=%s",
			 entity, start, end);
		LOG_INF("Fetching HA calendar: %s://%s:%u%s",
			PAPERDECK_HA_HTTPS ? "https" : "http",
			PAPERDECK_HA_HOST, PAPERDECK_HA_PORT, path);

		memset(&result, 0, sizeof(result));
		ret = fetch_ha_path(path, ha_response_buf, sizeof(ha_response_buf),
				    &result);
		if (ret != 0 || result.status_code != 200U) {
			LOG_WRN("HA calendar fetch failed: entity=%s ret=%d status=%u body=%.160s",
				entity, ret, result.status_code, ha_response_buf);
			failed_count++;
			continue;
		}

		fetched_count++;
		LOG_INF("HA calendar body bytes=%zu%s entity=%s preview=%.96s",
			result.body_len, result.truncated ? " truncated" : "",
			entity, ha_response_buf);

		parsed_count = parse_ha_calendar_events(ha_response_buf, entity,
							parsed_count);
	}

	if (fetched_count == 0U) {
		LOG_WRN("No HA calendars fetched successfully; failures=%zu",
			failed_count);
		clear_agenda("UNAVAILABLE");
		return;
	}

	if (parsed_count == 0U) {
		LOG_WRN("HA calendars parsed no events");
		clear_agenda("NO EVENTS");
		return;
	}

	agenda_count = parsed_count;
	LOG_INF("Parsed %zu HA calendar event(s) from %zu calendar(s), failures=%zu",
		agenda_count, fetched_count, failed_count);
}

static void fetch_ha_state_value(const char *entity, char *value, size_t value_size,
				 size_t max_chars)
{
	struct paperdeck_http_result result = {0};
	char path[HA_PATH_BUF_SIZE];
	int ret;

	if (value_size > 0U) {
		value[0] = '\0';
	}

	snprintk(path, sizeof(path), "/api/states/%s", entity);
	LOG_INF("Fetching HA state: %s", entity);

	ret = fetch_ha_path(path, ha_response_buf, sizeof(ha_response_buf), &result);
	if (ret != 0 || result.status_code != 200U) {
		LOG_WRN("HA state fetch failed: entity=%s ret=%d status=%u body=%.120s",
			entity, ret, result.status_code, ha_response_buf);
		return;
	}

	if (!json_copy_string_value(ha_response_buf, "\"state\"", NULL,
				    value, value_size, max_chars)) {
		LOG_WRN("HA state missing string value: entity=%s body=%.120s",
			entity, ha_response_buf);
	}
}

void dashboard_fetch_today_info(void)
{
	char state[40];
	char namedays[sizeof(today_namedays)];

	today_date_valid = false;
	fetch_ha_state_value(PAPERDECK_HA_DATE_TIME_ENTITY, state, sizeof(state), 0U);
	if (state[0] != '\0') {
		apply_ha_date_time_state(state);
	}
	if (!today_date_valid) {
		LOG_WRN("HA date/time state unusable: entity=%s state=\"%s\"",
			PAPERDECK_HA_DATE_TIME_ENTITY, state);
		clear_today("UNAVAILABLE");
		return;
	}
	today_available = true;
	LOG_INF("HA date/time parsed: %s %s %s, next midnight in %u second(s)",
		today_weekday, today_date, today_time, today_seconds_until_midnight);

	fetch_ha_state_value(PAPERDECK_HA_NAMEDAYS_ENTITY, namedays, sizeof(namedays),
			     0U);
	today_namedays[0] = '\0';
	if (namedays[0] != '\0') {
		copy_namedays_that_fit(today_namedays, sizeof(today_namedays), namedays,
				       NAMEDAYS_DISPLAY_MAX);
	}
}

static void format_forecast_hour(const char *datetime, char *out, size_t out_size)
{
	const char *time_start = strchr(datetime, 'T');

	if (time_start != NULL && strlen(time_start) >= 6U) {
		snprintk(out, out_size, "%.5s", time_start + 1);
		return;
	}

	snprintk(out, out_size, "--:--");
}

static bool forecast_minutes_from_datetime(const char *datetime, int *minutes)
{
	const char *time_start = strchr(datetime, 'T');
	int hour;
	int minute;

	if (time_start == NULL ||
	    sscanf(time_start + 1, "%d:%d", &hour, &minute) != 2 ||
	    hour < 0 || hour > 23 || minute < 0 || minute > 59) {
		return false;
	}

	*minutes = hour * 60 + minute;
	return true;
}

static size_t parse_ha_weather_forecast(char *json)
{
	static const int target_minutes[FORECAST_ITEMS] = {
		9 * 60,
		15 * 60,
		21 * 60,
	};
	const char *forecast_pos = strstr(json, "\"forecast\"");
	const char *cursor = forecast_pos;
	size_t count = 0U;
	int best_delta[FORECAST_ITEMS] = {
		FORECAST_MAX_DELTA_MINUTES,
		FORECAST_MAX_DELTA_MINUTES,
		FORECAST_MAX_DELTA_MINUTES,
	};

	if (forecast_pos == NULL) {
		return 0U;
	}

	while (true) {
		const char *item_start = strchr(cursor, '{');
		const char *item_end;
		char datetime[32];
		char condition[sizeof(forecast[0].condition)];
		char temperature[sizeof(forecast[0].temp)];
		int minutes;

		if (item_start == NULL) {
			break;
		}
		item_end = json_find_object_end(item_start);
		if (item_end == NULL) {
			break;
		}

		if (!json_copy_string_value(item_start, "\"datetime\"", item_end,
					    datetime, sizeof(datetime), 0U) ||
		    !json_copy_string_value(item_start, "\"condition\"", item_end,
					    condition, sizeof(condition), 0U) ||
		    !json_copy_temperature_value(item_start, temperature,
						 sizeof(temperature))) {
			cursor = item_end;
			continue;
		}
		if (!forecast_minutes_from_datetime(datetime, &minutes)) {
			cursor = item_end;
			continue;
		}

		for (size_t i = 0U; i < ARRAY_SIZE(forecast); i++) {
			int delta = minutes > target_minutes[i] ?
				    minutes - target_minutes[i] :
				    target_minutes[i] - minutes;

			if (delta >= best_delta[i]) {
				continue;
			}
			best_delta[i] = delta;
			format_forecast_hour(datetime, forecast[i].period,
					     sizeof(forecast[i].period));
			snprintk(forecast[i].condition, sizeof(forecast[i].condition),
				 "%s", condition);
			snprintk(forecast[i].temp, sizeof(forecast[i].temp), "%s",
				 temperature);
		}
		cursor = item_end;
	}

	for (size_t i = 0U; i < ARRAY_SIZE(best_delta); i++) {
		if (best_delta[i] < FORECAST_MAX_DELTA_MINUTES) {
			count++;
		}
	}

	return count;
}

static void set_weather_placeholder(void)
{
	snprintk(today_temperature, sizeof(today_temperature), "-- °C");
	snprintk(today_condition, sizeof(today_condition), "WEATHER");
	snprintk(today_weather_state, sizeof(today_weather_state), "cloudy");
}

void dashboard_fetch_weather_info(void)
{
	struct paperdeck_http_result result = {0};
	char path[HA_PATH_BUF_SIZE];
	char payload[96];
	char state[sizeof(today_weather_state)];
	char condition[sizeof(today_condition)];
	char temperature[sizeof(today_temperature)];
	size_t forecast_count;
	bool weather_state_available = false;
	bool temperature_ok = false;
	bool weather_restored = false;
	int ret;

	snprintk(path, sizeof(path), "/api/states/%s", PAPERDECK_HA_WEATHER_ENTITY);
	LOG_INF("Fetching HA weather: %s", PAPERDECK_HA_WEATHER_ENTITY);

	ret = fetch_ha_path(path, ha_response_buf, sizeof(ha_response_buf), &result);
	if (ret != 0 || result.status_code != 200U) {
		LOG_WRN("HA weather fetch failed: ret=%d status=%u bytes=%zu%s body=%.120s",
			ret, result.status_code, result.body_len,
			result.truncated ? " truncated" : "", ha_response_buf);
		set_weather_placeholder();
		clear_forecast_optional("UNAVAILABLE");
		return;
	}
	LOG_INF("HA weather body bytes=%zu%s preview=%.96s",
		result.body_len, result.truncated ? " truncated" : "",
		ha_response_buf);

	weather_restored = json_bool_value_is_true(ha_response_buf, "\"restored\"");
	if (json_copy_string_value(ha_response_buf, "\"state\"", NULL,
				   state, sizeof(state), 0U)) {
		if (strcmp(state, "unavailable") == 0 || strcmp(state, "unknown") == 0) {
			LOG_WRN("HA weather entity not live: entity=%s state=%s restored=%u",
				PAPERDECK_HA_WEATHER_ENTITY, state, weather_restored);
			set_weather_placeholder();
			clear_forecast_optional("UNAVAILABLE");
			return;
		}
		snprintk(today_weather_state, sizeof(today_weather_state), "%s",
			 state);
		weather_state_available = true;
		if (json_copy_string_value(ha_response_buf, "\"state\"", NULL,
					   condition, sizeof(condition),
					   WEATHER_CONDITION_DISPLAY_MAX)) {
			uppercase_ascii(condition);
			snprintk(today_condition, sizeof(today_condition), "%s",
				 condition);
		}
	}
	if (json_copy_temperature_value(ha_response_buf, temperature,
					sizeof(temperature))) {
		snprintk(today_temperature, sizeof(today_temperature), "%s",
			 temperature);
		temperature_ok = true;
	}
	if (!weather_state_available || !temperature_ok) {
		LOG_WRN("HA weather response missing state=%u temperature=%u body=%.160s",
			weather_state_available, temperature_ok, ha_response_buf);
		if (!weather_state_available) {
			set_weather_placeholder();
			clear_forecast_optional("UNAVAILABLE");
			return;
		}
		snprintk(today_temperature, sizeof(today_temperature), "-- °C");
	}

	snprintk(payload, sizeof(payload),
		 "{\"entity_id\":\"%s\",\"type\":\"hourly\"}",
		 PAPERDECK_HA_WEATHER_ENTITY);
	ret = post_ha_path("/api/services/weather/get_forecasts?return_response",
			   payload, ha_response_buf, sizeof(ha_response_buf),
			   &result);
	if (ret != 0 || result.status_code != 200U) {
		LOG_WRN("HA forecast fetch failed: ret=%d status=%u bytes=%zu%s body=%.120s",
			ret, result.status_code, result.body_len,
			result.truncated ? " truncated" : "", ha_response_buf);
		clear_forecast_optional("UNAVAILABLE");
		return;
	}
	LOG_INF("HA forecast body bytes=%zu%s preview=%.96s",
		result.body_len, result.truncated ? " truncated" : "",
		ha_response_buf);

	forecast_count = parse_ha_weather_forecast(ha_response_buf);
	if (forecast_count < ARRAY_SIZE(forecast)) {
		LOG_WRN("HA forecast parsed too few items: %zu/%zu body=%.160s",
			forecast_count, ARRAY_SIZE(forecast), ha_response_buf);
		clear_forecast_optional("UNAVAILABLE");
		return;
	}
	forecast_available = true;
	LOG_INF("Parsed %zu HA forecast item(s)", forecast_count);
}
