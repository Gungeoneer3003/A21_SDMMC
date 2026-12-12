#include "rtc.h"
#include "stm32l476xx.h"
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>

#define CPU_FREQ_HZ 4000000U
#define DBP_TIMEOUT_MS 100U
#define LSE_TIMEOUT_MS 5000U
#define RTC_INIT_TIMEOUT_MS 100U
#define CYCLES_PER_MS (CPU_FREQ_HZ / 1000U)
#define RTC_ASYNC_PRESCALER 127U
#define RTC_SYNC_PRESCALER 255U

static const char *const days[] =
{
    "Err",
    "Mon",
    "Tue",
    "Wed",
    "Thu",
    "Fri",
    "Sat",
    "Sun"
};

// BCD <-> Decimal helper functions
static uint8_t BCD_to_Decimal(uint8_t bcd)
{
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

static uint8_t Decimal_to_BCD(uint8_t decimal)
{
    return ((decimal / 10) << 4) |
           (decimal % 10);
}

///////////////////
// RTC functions //
///////////////////

// Set up the clock, set the time, and start it
bool RTC_init(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    // Enable power interface clock
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;

    // Enable backup domain write access
    PWR->CR1 |= PWR_CR1_DBP;

    // Wait until DBP is set
    uint32_t start = DWT->CYCCNT;

    while (!(PWR->CR1 & PWR_CR1_DBP))
    {
        if ((uint32_t)(DWT->CYCCNT - start) >=
            DBP_TIMEOUT_MS * CYCLES_PER_MS)
        {
            return false;
        }
    }

    RCC->BDCR |= RCC_BDCR_LSEON;

    // Wait for oscillator readiness
    start = DWT->CYCCNT;
    while (!(RCC->BDCR & RCC_BDCR_LSERDY))
    {
        if ((uint32_t)(DWT->CYCCNT - start) >=
            LSE_TIMEOUT_MS * CYCLES_PER_MS)
        {
            return false;
        }
    }

    // Select LSE using RTCSEL (01)
    uint32_t rtcClock = RCC->BDCR & RCC_BDCR_RTCSEL;

    // If no clock has been selected
    if (rtcClock == 0)
    {
        RCC->BDCR |= RCC_BDCR_RTCSEL_0;
    }
    else if (rtcClock != RCC_BDCR_RTCSEL_0)
    {
        return false;
    }

    // Enable RTC
    RCC->BDCR |= RCC_BDCR_RTCEN;

    // Disable RTC register write protection
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;

    RTC->ISR |= RTC_ISR_INIT;
    start = DWT->CYCCNT;

    // Check timeout
    // On timeout, clear INIT,
    // restore write protection and return false
    while (!(RTC->ISR & RTC_ISR_INITF))
    {

        if ((uint32_t)(DWT->CYCCNT - start) >=
            RTC_INIT_TIMEOUT_MS * CYCLES_PER_MS)
        {
            RTC->ISR &= ~RTC_ISR_INIT;
            RTC->WPR = 0xFF;
            return false;
        }
    }

    // Configure prescalers
    RTC->PRER = RTC_SYNC_PRESCALER;
    RTC->PRER |= (RTC_ASYNC_PRESCALER
                  << RTC_PRER_PREDIV_A_Pos);

    // Configure 24-hour time format
    RTC->CR &= ~RTC_CR_FMT;

    // Set initial time (RTC->TR)
    RTC->TR = 0x00135800;

    // Set initial date (RTC->DR)
    RTC->DR = 0x00269210;

    // Exit initialization mode
    RTC->ISR &= ~RTC_ISR_INIT;

    // Wait for shadow register synchronization
    start = DWT->CYCCNT;

    while (!(RTC->ISR & RTC_ISR_RSF))
    {
        if ((uint32_t)(DWT->CYCCNT - start) >=
            RTC_INIT_TIMEOUT_MS * CYCLES_PER_MS)
        {
            RTC->WPR = 0xFF;
            return false;
        }
    }

    // Restore RTC register write protection
    RTC->WPR = 0xFF;
    return true;
}

// Get the time for displaying it
char *RTC_getTime(void)
{
    static char timeString[13];

    // Extract the register values
    uint32_t time = RTC->TR;
    uint32_t date = RTC->DR;

    // Get the weekday
    uint8_t weekday = (date >> 13) & 0x07;

    // Extract and convert BCD fields
    uint8_t hours = BCD_to_Decimal((time >> 16) & 0x3F);

    // Extract and convert minutes
    uint8_t minutes = BCD_to_Decimal((time >> 8) & 0x7F);

    // Extract and convert seconds
    uint8_t seconds = BCD_to_Decimal((time) & 0x7F);

    // Format the string
    snprintf(timeString, sizeof(timeString),
             "%s %02u:%02u:%02u",
             days[weekday],
             (unsigned)hours,
             (unsigned)minutes,
             (unsigned)seconds);

    return timeString;
}

// A function that sets the time to the time 5 seconds before the hour
// This should help for demo purposes
bool RTC_setDemoTime(void)
{
    // Preserve the current hour
    uint32_t hour = RTC->TR & 0x003F0000;
    (void)RTC->DR;

    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;

    RTC->ISR |= RTC_ISR_INIT;

    // Reuse INITF waiting loop
    // including timeout and failure cleanup
    uint32_t start = DWT->CYCCNT;
    while (!(RTC->ISR & RTC_ISR_INITF))
    {

        if ((uint32_t)(DWT->CYCCNT - start) >=
            RTC_INIT_TIMEOUT_MS * CYCLES_PER_MS)
        {
            RTC->ISR &= ~RTC_ISR_INIT;
            RTC->WPR = 0xFF;
            return false;
        }
    }

    // Preserve hours, set minutes and seconds
    RTC->TR = hour | 0x00005955;

    RTC->ISR &= ~RTC_ISR_INIT;

    // Reuse INITF waiting loop
    // including timeout and failure cleanup
    start = DWT->CYCCNT;
    while (!(RTC->ISR & RTC_ISR_RSF))
    {
        if ((uint32_t)(DWT->CYCCNT - start) >=
            RTC_INIT_TIMEOUT_MS * CYCLES_PER_MS)
        {
            RTC->WPR = 0xFF;
            return false;
        }
    }

    RTC->WPR = 0xFF;

    return true;
}

bool RTC_setAlarm(alarmTime alarm)
{
    // Validate parameter ranges
    if (
        alarm.weekday < 1 || alarm.weekday > 7 ||
        alarm.hours > 23 ||
        alarm.minutes > 59 ||
        alarm.seconds > 59)
        return false;

    // Disable RTC register write protection
    RTC->WPR = 0xCA;
    RTC->WPR = 0x53;

    // Disable Alarm A and its interrupt
    RTC->CR &= ~(RTC_CR_ALRAE | RTC_CR_ALRAIE);

    uint32_t start = DWT->CYCCNT;
    while (!(RTC->ISR & RTC_ISR_ALRAWF))
    {
        if ((uint32_t)(DWT->CYCCNT - start) >=
            RTC_INIT_TIMEOUT_MS * CYCLES_PER_MS)
        {
            RTC->WPR = 0xFF;
            return false;
        }
    }

    // Configure weekday and alarm time
    RTC->ALRMAR =
        RTC_ALRMAR_WDSEL |
        ((uint32_t)alarm.weekday << 24) |
        ((uint32_t)Decimal_to_BCD(alarm.hours) << 16) |
        ((uint32_t)Decimal_to_BCD(alarm.minutes) << 8) |
        ((uint32_t)Decimal_to_BCD(alarm.seconds) << 0);

    // Do not compare subseconds
    RTC->ALRMASSR = 0;

    // Clear previous alarm flag
    RTC->ISR &= ~RTC_ISR_ALRAF;

    // Enable Alarm A
    RTC->CR |= RTC_CR_ALRAE;

    RTC->WPR = 0xFF;

    return true;
}



char *RTC_getAlarm(void)
{
    static char alarmString[13];

    uint32_t alarm = RTC->ALRMAR;

    uint8_t weekday = (alarm >> 24) & 0x0F;

    uint8_t hours =
        BCD_to_Decimal((alarm >> 16) & 0x3F);

    // Extract minutes
    uint8_t minutes =
        BCD_to_Decimal((alarm >> 8) & 0x7F);

    // Extract seconds
    uint8_t seconds =
        BCD_to_Decimal((alarm >> 0) & 0x7F);

    // Format the string
    snprintf(alarmString, sizeof(alarmString),
         "%s %02u:%02u:%02u",
         days[weekday],
         (unsigned)hours,
         (unsigned)minutes,
         (unsigned)seconds);

    return alarmString;
}

void RTC_checkAlarm(void)
{
    if (RTC->ISR & RTC_ISR_ALRAF)
    {
        // Turn on onboard LED
        GPIOA->BSRR = (1U << 5);

        // Acknowledge alarm
        RTC->ISR &= ~RTC_ISR_ALRAF;
    }
}

uint32_t RTC_getCycle(void)
{
    return DWT->CYCCNT;
}