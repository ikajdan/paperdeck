#ifndef CALENDAR_QUIRKS_H
#define CALENDAR_QUIRKS_H

#include <stddef.h>

void calendar_quirks_apply(const char *calendar_entity,
			   char *summary, size_t summary_size,
			   char *time, size_t time_size);

#endif
