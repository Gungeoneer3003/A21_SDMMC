/* CPE 3160
 * John Oliver
 *
 * P3 - Function Generator
 * Chris Amey
 */

#include "stdbool.h"
#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_gpio.h"
#include "stm32l4xx_hal_gpio_ex.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "init.h"
#include "keypad.h"
#include "dfplayer.h"
#include "pir.h"
#include "rng.h"
#include "lcd.h"
#include "rtc.h"

#define AVAILABLE_SONGS 2
#define CPU_FREQ_HZ 4000000U
#define MOTION_TIMEOUT (5U * CPU_FREQ_HZ)
#define MUSIC_DURATION (5U * CPU_FREQ_HZ)
#define CHOICE_DURATION (3U * CPU_FREQ_HZ)
#define LONG_PRESS_CYCLES 4000000U
#define DEBOUNCE_CYCLES   200000U
#define ALARM_COUNT (sizeof(alarms) / sizeof(alarms[0]))

const alarmTime alarms[] = {
    {4, 14, 0, 0},
    {4, 14, 0, 5},
    {5, 14, 0, 0},
    {5, 14, 0, 5}
};


// Function Prototypes
int main(void);
void addB1Button(void);

void addB1Button(void)
{
	// Configure B1 as an input
	RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;

	GPIOC->MODER &= ~(3U << 26);
	GPIOC->PUPDR &= ~(3U << 26);

	return;
}

int main(void)
{
	HAL_Init();
	DFPlayer_init();
	// gpio_init();
	PIR_init();
	RNG_init();
	lcd_gpio_init();
	LCD_init(true, false, true, true, true, false);
	addB1Button();

	if (!RTC_init())
	{
		LCD_print("RTC INIT FAILED", FIRST);
	}

	GPIOA->BSRR = (1U << 21); // Turn LED off

	uint8_t selectedAlarm = 0;
	const alarmTime *alarm = &alarms[selectedAlarm];
	if (!RTC_setAlarm(*alarm))
	{
		LCD_print("ALARM ERROR", FIRST);
	}

	bool recentMotion = false;
	bool playingMusic = false;
	bool previousButton = false;

	uint32_t randNum = 0;
	uint32_t lastMotion = 0;
	uint32_t musicStart = 0;
	uint32_t lastTime = UINT32_MAX;
	uint32_t buttonStart = 0;
	uint32_t pressDuration = 0;

	while (true)
	{
		// Section A: Detect and act on motion
		uint32_t now = RTC_getCycle();
		if (GPIOB->IDR & (1U << 0))
		{
			lastMotion = now;
			recentMotion = true;
		}

		if (recentMotion &&
			(uint32_t)(now - lastMotion) >= MOTION_TIMEOUT)
		{
			recentMotion = false;
		}


		// Section B: 
		bool buttonPressed = !(GPIOC->IDR & (1U << 13));

		// Button has just been pressed
		if (buttonPressed && !previousButton)
		{
			buttonStart = RTC_getCycle();
		}

		// Button has just been released
		if (!buttonPressed && previousButton)
		{
			pressDuration = RTC_getCycle() - buttonStart;

			if (pressDuration >= LONG_PRESS_CYCLES)
			{
				RTC_setDemoTime();
			}
			else if (pressDuration >= DEBOUNCE_CYCLES)
			{
				selectedAlarm = (selectedAlarm + 1) % ALARM_COUNT;
				alarm = &alarms[selectedAlarm];

				if (!RTC_setAlarm(*alarm))
				{
					LCD_print("ALARM ERROR", FIRST);
				}
			}
		}

		previousButton = buttonPressed;

		// Section C: Displaying time and check
		uint32_t currentTime = RTC->TR;
		(void)RTC->DR;

		if (currentTime != lastTime)
		{
			lastTime = currentTime;

			LCD_print(RTC_getTime(), FIRST);

			if (playingMusic &&
				(uint32_t)(DWT->CYCCNT - musicStart) < CHOICE_DURATION) {
				LCD_print(RNG_getString(randNum), SECOND);
			}
			else {
				LCD_print(RTC_getAlarm(), SECOND);
			}
			

			// Check whether minutes and seconds are zero
			bool onTheHour =
				(currentTime & 0x00007F7F) == 0;

			if (onTheHour && recentMotion && !playingMusic)
			{
				// Generate a random track
				randNum = RNG_getNumber();
				int choice = (randNum % AVAILABLE_SONGS) + 1;
				uint8_t currentHour = RTC_getHour();

				DFPlayer_playFolder(currentHour + 1, choice);

				musicStart = DWT->CYCCNT;
				playingMusic = true;
			}
		}

		// Section D: Stop the chime after 5 seconds
		if (playingMusic &&
			(uint32_t)(DWT->CYCCNT - musicStart) >= MUSIC_DURATION)
		{
			DFPlayer_stop();

			playingMusic = false;
		}

		// Section E: Check the RTC alarm
		RTC_checkAlarm();
	}

	// uint32_t randNum = RNG_getNumber();
	// int choice = (randNum % AVAILABLE_SONGS) + 1;

	// DFPlayer_play(choice);

	// LCD_clear();
	// LCD_print(RTC_getTime(), FIRST);

	// HAL_Delay(5000);

	// LCD_print(RTC_getTime(), FIRST);

	// DFPlayer_stop();
}
