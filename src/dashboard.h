#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <stdbool.h>
#include <stdint.h>

void dashboard_set_offline(void);
void dashboard_fetch_home_assistant(void);
void dashboard_display(void);
void dashboard_clear_error(void);
bool dashboard_has_error(void);
uint32_t dashboard_sleep_seconds(void);

#endif
