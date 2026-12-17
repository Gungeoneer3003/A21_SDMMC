#include "sdmmc.h"

#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_gpio_ex.h"
#include "terminal.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

// Function Prototypes
static void sdmmc_delay(uint32_t ms);
static void sdmmc_gpio(void);
static void sdmmc_clock(void);
static void sdmmc_peripheral(void);
static uint32_t sdmmc_sendCommand(uint8_t cmd,
                                  uint32_t arg,
                                  uint8_t response);

static void sdmmc_delay(uint32_t ms)
{
    // Disable SysTick
    SysTick->CTRL = 0;

    // Configure reload value
    SysTick->LOAD = (4000U * ms) - 1U;

    // Clear current counter value
    SysTick->VAL = 0;

    // Select processor clock and enable counter
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk
                  | SysTick_CTRL_ENABLE_Msk;

    // Wait until the counter reaches zero
    while (!(SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk))
    {
        // Wait
    }

    // Disable SysTick
    SysTick->CTRL = 0;
}

static void sdmmc_gpio(void)
{
    // Enable GPIO clocks
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIODEN;

    // Configure MODER
    uint32_t startMODER = GPIO_MODER_MODE8_Pos; 
    for(uint32_t pos = startMODER, i = 0; i < 5; pos += 2U, i++) {
        GPIOC->MODER &= ~(0x3U << pos);
        GPIOC->MODER |= (0b10 << pos);
    }

    GPIOD->MODER &= ~(GPIO_MODER_MODE2_Msk);
    GPIOD->MODER |= (0b10 << GPIO_MODER_MODE2_Pos);

    // Configure AFR
    uint32_t startAFR = GPIO_AFRH_AFSEL8_Pos;
    for(uint32_t pos = startAFR, i = 0; i < 5; pos += 4U, i++) {
        GPIOC->AFR[1] &= ~(0xFU << pos);
        GPIOC->AFR[1] |= (GPIO_AF12_SDMMC1 << pos);
    }

    GPIOD->AFR[0] &= ~(0xFU << GPIO_AFRL_AFSEL2_Pos);
    GPIOD->AFR[0] |= (GPIO_AF12_SDMMC1 << GPIO_AFRL_AFSEL2_Pos);

    // Configure OTYPER
    // Clear all of them for push pull
    for(uint32_t pos = 8; pos <= 12; pos++) {
        GPIOC->OTYPER &= ~(0x1U << pos);
    }

    GPIOD->OTYPER &= ~(0x1U << 2);


    // Configure PUPDR
    // Clear all of them as there's internal resistors
    uint32_t startPUPDR = GPIO_PUPDR_PUPD8_Pos;
    for(uint32_t pos = startPUPDR, i = 0; i < 5; pos += 2U, i++) {
        GPIOC->PUPDR &= ~(0x3U << pos);
    }

    GPIOD->PUPDR &= ~(0x3U << GPIO_PUPDR_PUPD2_Pos);


    // Configure OSPEEDR
    // SDDMC is very high speed, so use high speed
    uint32_t startOSPEEDR = GPIO_OSPEEDER_OSPEEDR8;
    for(uint32_t mask = startOSPEEDR, i = 0; i < 5; mask <<= 2U, i++) {
        GPIOC->OSPEEDR |= (mask);
    }

    GPIOD->OSPEEDR |= (GPIO_OSPEEDER_OSPEEDR2);


    return;
}

static void sdmmc_clock(void)
{
    // Enable SDMMC peripheral clock
    RCC->APB2ENR |= RCC_APB2ENR_SDMMC1EN;

    // Configure PLL source
    // Use MSI and divide by 1
    RCC->PLLCFGR &= ~(RCC_PLLCFGR_PLLSRC);
    RCC->PLLCFGR |= RCC_PLLCFGR_PLLSRC_MSI;
    
    RCC->PLLCFGR &= ~(RCC_PLLCFGR_PLLM);

    
    // Configure PLLSAI1 to get 48 MHz from 4 MHz
    // Multiply by 24
    RCC->PLLSAI1CFGR &= ~(RCC_PLLSAI1CFGR_PLLSAI1N);
    RCC->PLLSAI1CFGR |= (24 << RCC_PLLSAI1CFGR_PLLSAI1N_Pos);

    // Divide by 2
    RCC->PLLSAI1CFGR &= ~(RCC_PLLSAI1CFGR_PLLSAI1Q);

    RCC->PLLSAI1CFGR |= RCC_PLLSAI1CFGR_PLLSAI1QEN;

    // Enable PLLSAI1 and wait for readiness
    RCC->CR |= RCC_CR_PLLSAI1ON;

    while (!(RCC->CR & RCC_CR_PLLSAI1RDY))
    {
        // Wait for PLL to stabilize
    }

    // Select CLK48 source
    RCC->CCIPR &= ~(RCC_CCIPR_CLK48SEL);
    RCC->CCIPR |= (RCC_CCIPR_CLK48SEL_0);

    return;
}

static void sdmmc_peripheral(void)
{
    // Configure CLKCR
    SDMMC1->CLKCR = (120U << SDMMC_CLKCR_CLKDIV_Pos);

    // Set power control to power-on
    SDMMC1->POWER |= SDMMC_POWER_PWRCTRL;

    // Enable the card clock
    SDMMC1->CLKCR |= SDMMC_CLKCR_CLKEN;

    // Allow card startup clock cycles
    // Allow 2ms delay
    sdmmc_delay(2);

    return;
}

void SDMMC_init(void) {
    sdmmc_gpio();
    Terminal_sendString("SDMMC GPIO configured.\r\n");

    // Configure SDMMC clocks
    sdmmc_clock();
    Terminal_sendString("SDMMC Clock configured.\r\n");

    // Configure SDMMC peripheral
    sdmmc_peripheral();
    Terminal_sendString("SDMMC peripheral ready.\r\n");

    // Initialize microSD card
    sdmmc_sendCommand(0, 0, 0);
}

static uint32_t sdmmc_sendCommand(uint8_t cmd,
                                  uint32_t arg,
                                  uint8_t response)
{
    // Log the command
    char cmdMsg[20]; 
    snprintf(cmdMsg, sizeof(cmdMsg), "Sending CMD %d...\r\n", cmd);
    Terminal_sendString(cmdMsg);

    // Clear previous command status flags
    uint32_t mask = SDMMC_ICR_CCRCFAILC | 
                    SDMMC_ICR_CTIMEOUTC |
                    SDMMC_ICR_CMDRENDC |
                    SDMMC_ICR_CMDSENTC;
    SDMMC1->ICR &= mask;

    // Load command argument
    SDMMC1->ARG = arg;

    // Configure and transmit command
    SDMMC1->CMD = (cmd << SDMMC_CMD_CMDINDEX_Pos)
                | (response << SDMMC_CMD_WAITRESP_Pos)
                | SDMMC_CMD_CPSMEN;

    // Wait for command completion
    while (!(SDMMC1->STA & SDMMC_STA_CMDSENT))
    {
        // Wait for command transmission
    }

    // Return status
    return SDMMC1->STA;
}


// Presumed functions for usage
void SDMMC_writeString(const char* str) {

    return;
}

void SDMMC_readString(char* buffer, uint32_t length) {

    return;
}