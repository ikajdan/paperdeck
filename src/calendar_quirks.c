#include "calendar_quirks.h"

#include <string.h>

#include <zephyr/sys/printk.h>

#define BIRTHDAY_CALENDAR_ENTITY "calendar.birthday"

static const char *first_birthday_name_word(const char *summary)
{
	const char *word = summary;

	while (*word == '?' || *word == ' ') {
		word++;
	}

	return word;
}

void calendar_quirks_apply(const char *calendar_entity,
			   char *summary, size_t summary_size,
			   char *time, size_t time_size)
{
	const char *word;
	size_t word_len;

	if (strcmp(calendar_entity, BIRTHDAY_CALENDAR_ENTITY) != 0) {
		return;
	}

	word = first_birthday_name_word(summary);
	word_len = strcspn(word, " \t\r\n");
	if (word_len > 0U) {
		snprintk(summary, summary_size, "%.*s Birthday", (int)word_len, word);
	} else {
		snprintk(summary, summary_size, "Birthday");
	}
	snprintk(time, time_size, "Whole Day");
}
