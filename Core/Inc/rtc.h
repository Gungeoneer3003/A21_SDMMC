// rtc.h
#ifndef rtc_h
#define rtc_h

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t weekday;
    uint8_t hours;
    uint8_t minutes;
    uint8_t seconds;
} alarmTime;

bool RTC_init(void);
char* RTC_getTime(void);
bool RTC_setDemoTime(void);
bool RTC_setAlarm(alarmTime alarm);
void RTC_checkAlarm(void);
uint32_t RTC_getCycle(void);
char *RTC_getAlarm(void);
uint8_t RTC_getHour(void);

#endif 