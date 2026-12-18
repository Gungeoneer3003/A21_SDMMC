/* CPE 3160
 * Dr. John Oliver
 * Chris Amey
 * 15th December 2026
 *
 * A21 - SDMMC
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "stm32l476xx.h"
#include "terminal.h"
#include "sdmmc.h"

#define CLEAR_DISPLAY_LINES 50
#define COUNTER_BLOCK 100U
#define COUNTER_MAGIC 0xA21CAFE1U
#define BUTTON_PIN 13U
#define BUTTON_MASK (1U << BUTTON_PIN)

typedef struct
{
    uint32_t magic;
    uint32_t count;
} CounterData_t;

// Taken from Chris's P3 project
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
    Terminal_init();
    addB1Button();

    for (int i = 0; i < CLEAR_DISPLAY_LINES; i++)
        Terminal_sendString("\n");

    Terminal_sendString("A21 - Terminal SDMMC Counter\r\n");

    if (!SDMMC_init())
    {
        Terminal_sendString("Failed to initialize SDMMC.\n");
        Terminal_sendString("Please try again.\n");

        while (1)
        {
        }
    }

    static uint8_t buffer[SDMMC_BLOCK_SIZE];

    CounterData_t counter;

    if (!SDMMC_readBlock(COUNTER_BLOCK, buffer))
    {
        Terminal_sendString("Counter read failed.\r\n");
        while (1)
        {
        }
    }

    memcpy(&counter, buffer, sizeof(counter));

    if (counter.magic != COUNTER_MAGIC)
    {
        counter.magic = COUNTER_MAGIC;
        counter.count = 0U;
    }

    bool buttonPress = false;
    bool writeStatus = false;

    char msg[48];
    snprintf(msg, sizeof(msg), "Starting count: %u\n", (unsigned int)(counter.count));
    Terminal_sendString(msg);

    while (1)
    {
        buttonPress = !(GPIOC->IDR & (1U << 13));

        if (buttonPress)
        {
            SDMMC_delay(20U);

            buttonPress = !(GPIOC->IDR & (1U << 13));
            if (buttonPress)
            {
                counter.count += 1;

                memcpy(buffer, &counter, sizeof(counter));

                // Save
                writeStatus = SDMMC_writeBlock(COUNTER_BLOCK,
                                               buffer);

                if (writeStatus)
                {
                    snprintf(msg, sizeof(msg), "Current count: %u\n", (unsigned int)(counter.count));
                    Terminal_sendString(msg);
                }
                else
                {
                    Terminal_sendString("Write failed. Please reboot.\n");
                    return 1;
                }

                // wait for release
                while (buttonPress)
                {
                    buttonPress = !(GPIOC->IDR & (1U << 13));
                }
                SDMMC_delay(20U);
            }
        }
    }
}
