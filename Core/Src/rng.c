#include "rng.h"
#include "stm32l476xx.h"

#include "stdbool.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_gpio.h"
#include "stm32l4xx_hal_gpio_ex.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define RNG_MAX_ATTEMPTS 1000U
#define RNG_ERROR_MASK (RNG_SR_SECS | RNG_SR_SEIS \
                            | RNG_SR_CEIS | RNG_SR_CECS)

void RNG_init(void)
{
    // Enable RNG peripheral bus clock
    RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;

    // Clear the RNG clock selection field
    RCC->CCIPR &= ~RCC_CCIPR_CLK48SEL_Msk;

    // Select MSI as the RNG clock source
    RCC->CCIPR |= RCC_CCIPR_CLK48SEL_Msk;    

    // Disable RNG interrupts (polling mode)
    RNG->CR &= ~RNG_CR_IE;

    // Enable random number generation
    RNG->CR |= RNG_CR_RNGEN;
}

uint32_t RNG_getNumber(void)
{
    // Check for RNG errors
    if(RNG->SR & RNG_ERROR_MASK)  
        return 0;   // Constantly returning 0 should act as a sentinel value

    // Wait for DRDY, checking errors
    // and including a timeout
    int attempt = 0;
    
    while(!(RNG->SR & RNG_SR_DRDY)) {
        // Check for RNG errors
        if(RNG->SR & RNG_ERROR_MASK)  
            return 0;   // Constantly returning 0 should as sentinel value

        attempt++;

        if (attempt == RNG_MAX_ATTEMPTS) 
            return 0;   // No luck ;-;
    }

    // Read RNG->DR and validate the result
    uint32_t data = RNG->DR;
    return data;
}

char* RNG_getString(uint32_t randNum) {
    static char rngString[17];

    snprintf(rngString, sizeof(rngString),
         			"RNG: -11lu", (unsigned long)randNum);

    return rngString;
}