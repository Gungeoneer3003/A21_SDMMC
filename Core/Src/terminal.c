#include "terminal.h"

#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_gpio_ex.h"
#include <stdint.h>
#include <math.h>
#include <string.h>

// Globals
static int f_usart = 4e6;
static int baudRate = 115200;

static void uart_gpio(void) {
    // Select and start USART1
    RCC->APB1ENR1 |= (RCC_APB1ENR1_USART2EN);
    RCC->CCIPR &= ~(RCC_CCIPR_USART2SEL); //0x00

    // Configure GPIO
	RCC->AHB2ENR |= (RCC_AHB2ENR_GPIOAEN);

    // PA2 = TX, PA3 = RX
	GPIOA->MODER &= ~(GPIO_MODER_MODE2_Msk | GPIO_MODER_MODE3_Msk);
	GPIOA->MODER |= (0b10 << GPIO_MODER_MODE2_Pos) | (0b10 << GPIO_MODER_MODE3_Pos);

    // Select AF7 using AFR[0]
    GPIOA->AFR[0] &= ~(GPIO_AFRL_AFSEL2_Msk | GPIO_AFRL_AFSEL3_Msk);
	GPIOA->AFR[0] |= (GPIO_AF7_USART2 << GPIO_AFRL_AFSEL2_Pos) | (GPIO_AF7_USART2 << GPIO_AFRL_AFSEL3_Pos);

    // Configure PA2 as push-pull
    GPIOA->OTYPER &= ~(1U << 2);

    // Configure PUPDR and no pull for TX and pull-up for RX
    GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD2 | GPIO_PUPDR_PUPD3);
    GPIOA->PUPDR |= (1 << GPIO_PUPDR_PUPD3_Pos);
    
    // Configure both as low speed
    GPIOA->OSPEEDR &= ~(GPIO_OSPEEDR_OSPEED2 | GPIO_OSPEEDR_OSPEED3);

    return;
}

static void uart_init(void) {
    uart_gpio();

    USART2->CR1 &= ~USART_CR1_UE;

    // Set 8-bit word length, no parity, oversampling by 16
    USART2->CR1 &= ~(USART_CR1_M1 | USART_CR1_M0);
    USART2->CR1 &= ~(USART_CR1_PCE);
    USART2->CR1 &= ~(USART_CR1_OVER8);

    // Enable transmitter and receiver
    USART2->CR1 |= USART_CR1_TE;
    USART2->CR1 |= USART_CR1_RE;

    // Clear stop field and asynch comm's
    USART2->CR2 &= ~(USART_CR2_STOP | USART_CR2_CLKEN);

    // Disable hardware flow control
    USART2->CR3 &= ~(USART_CR3_CTSE | USART_CR3_RTSE);


    // Assuming a 4 MHz USART clock
    // Set the Baudrate
    USART2->BRR = (int)(round((double)f_usart / baudRate));

    // Enable USART peripheral
    USART2->CR1 |= USART_CR1_UE;


    // Wait for USART hardware readiness
    while (!(USART2->ISR & USART_ISR_TEACK))
    {
        // Wait for transmitter to become ready
    }

    while (!(USART2->ISR & USART_ISR_REACK))
    {
        // Wait for receiver to become ready
    }

    return;
}

static void uart_sendByte(uint8_t data) {
    while(!(USART2->ISR & USART_ISR_TXE)) 
    {
        // Wait until TXE is set
    }

    USART2->TDR = data; 
}

//*********************//
//  Terminal Commands  //
//*********************//

void Terminal_init(void) {
    uart_init();

    // More stuff here?

    return;
}



void Terminal_sendByte(uint8_t data) {
    // Error handling or other stuff here?
    
    uart_sendByte(data);

    return;
}


void Terminal_sendString(const char *str) {
    // Take each byte and send it
    int length = strlen(str);

    // Error handling or other stuff here?

    for(int i = 0; i < length; i++) {
        Terminal_sendByte(str[i]);
    }

    return;
}
