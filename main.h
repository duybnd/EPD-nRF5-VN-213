#ifndef _MAIN_H_
#define _MAIN_H_

#include <stdint.h>

uint32_t timestamp(void);
void set_timestamp(uint32_t timestamp);
void sleep_mode_enter(void);
void app_feed_wdt(void);
uint32_t app_uptime_ms(void);

#endif
