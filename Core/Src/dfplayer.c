#include "dfplayer.h"

#include "stdbool.h"
#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include <stdint.h>
#include <math.h>
#include <stm32l4xx_hal_gpio_ex.h>

// Function prototypes
void sendCommand(uint8_t cmd, uint16_t param);



// Globals
enum {packetSize = 10};
int f_usart = 4e6;
int baudRate = 9600;

uint8_t startByte = 0x7E;
uint8_t endByte = 0xEF;
uint8_t versionByte = 0xFF;
uint8_t msgLenByte = 0x06;
uint8_t feedbackByte = 0x00;
uint8_t packet[packetSize];

uint16_t checkSumDef; 






void uart_init(void) {
    // Select and start USART1
    RCC->APB2ENR |= (RCC_APB2ENR_USART1EN);
    RCC->CCIPR &= ~(RCC_CCIPR_USART1SEL); //0x00

    // Configure GPIO
	RCC->AHB2ENR |= (RCC_AHB2ENR_GPIOAEN);

    // PA9 = TX, PA10 = RX
	GPIOA->MODER &= ~(GPIO_MODER_MODE9_Msk | GPIO_MODER_MODE10_Msk);
	GPIOA->MODER |= (0b10 << GPIO_MODER_MODE9_Pos) | (0b10 << GPIO_MODER_MODE10_Pos);

    // Select AF7 using AFR[1]
    GPIOA->AFR[1] &= ~(GPIO_AFRH_AFSEL9_Msk | GPIO_AFRH_AFSEL10_Msk);
	GPIOA->AFR[1] |= (GPIO_AF7_USART1 << GPIO_AFRH_AFSEL9_Pos) | (GPIO_AF7_USART1 << GPIO_AFRH_AFSEL10_Pos);

    // Configure PA9 as push-pull
    GPIOA->OTYPER &= ~(1U << 9);

    // Configure PUPDR and no pull for TX and pull-up for RX
    GPIOA->PUPDR &= ~(GPIO_PUPDR_PUPD9 | GPIO_PUPDR_PUPD10);
    GPIOA->PUPDR |= (1 << GPIO_PUPDR_PUPD10_Pos);
    
    // Configure both as low speed
    GPIOA->OSPEEDR &= ~(GPIO_OSPEEDR_OSPEED9 | GPIO_OSPEEDR_OSPEED10);

    USART1->CR1 &= ~USART_CR1_UE;

    // Set 8-bit word length, no parity, oversampling by 16
    USART1->CR1 &= ~(USART_CR1_M1 | USART_CR1_M0);
    USART1->CR1 &= ~(USART_CR1_PCE);
    USART1->CR1 &= ~(USART_CR1_OVER8);

    // Enable transmitter and receiver
    USART1->CR1 |= USART_CR1_TE;
    USART1->CR1 |= USART_CR1_RE;

    // Clear stop field and asynch comm's
    USART1->CR2 &= ~(USART_CR2_STOP | USART_CR2_CLKEN);

    // Disable hardware flow control
    USART1->CR3 &= ~(USART_CR3_CTSE | USART_CR3_RTSE);


    // Assuming a 4 MHz USART clock
    // Set the Baudrate
    USART1->BRR = (int)(round((double)f_usart / baudRate));

    // Enable USART peripheral
    USART1->CR1 |= USART_CR1_UE;


    // Wait for USART hardware readiness
    while (!(USART1->ISR & USART_ISR_TEACK))
    {
        // Wait for transmitter to become ready
    }

    while (!(USART1->ISR & USART_ISR_REACK))
    {
        // Wait for receiver to become ready
    }

    return;
}

void uart_sendByte(uint8_t data) {
    while(!(USART1->ISR & USART_ISR_TXE)) 
    {
        // Wait until TXE is set
    }

    USART1->TDR = data; 
}

void DFPlayer_init(void) {
    HAL_Init();

    //Dfplayer uses uart1 
    uart_init();

    // Set up the packet and pre-sum
    packet[0] = startByte;
    packet[1] = versionByte;
    packet[2] = msgLenByte;
    packet[4] = feedbackByte;
    packet[9] = endByte;

    checkSumDef = versionByte + msgLenByte + feedbackByte; 

    // Allow the DFplayer to power up
    HAL_Delay(3000);

    // Reset and wait again
    DFPlayer_reset();
    HAL_Delay(3000);

    // Select microSD card
    sendCommand(0x09, 0x0002);

    // Set default volume
    DFPlayer_setVolume(15);

    return;
}

void sendCommand(uint8_t cmd, uint16_t param) {
    // Put in the specific command 
    packet[3] = cmd;

    // Put in the parameters that follow
    // This is stuff like "what volume"
    // Parameters are 16 bits
    packet[5] = (uint8_t)(param >> 8);      //PH
    packet[6] = (uint8_t)(param & 0xFF);    //PL
    
    // Check sum (sum of packet[1-6])
    // It should be a two's complement
    uint16_t sum = checkSumDef + packet[3] + packet[5] + packet[6];
    sum = 0x10000 - sum;

    packet[7] = (uint8_t)(sum >> 8);      //CH
    packet[8] = (uint8_t)(sum & 0xFF);    //CL


    // Packet is done 
    // Transmit over UART 
    for(int i = 0; i < packetSize; i++)
        uart_sendByte(packet[i]);
    
    HAL_Delay(200);
    return; 
}

/************* Commands *************/

void DFPlayer_reset(void) {
    DFPlayer_stop();
    sendCommand(0x0C, 0x0000);

    return;
}

void DFPlayer_setVolume(uint8_t volume) {
    sendCommand(0x06, volume);

    return;
}

void DFPlayer_play(uint16_t filenum) {
    sendCommand(0x12, filenum);

    return;
}

void DFPlayer_playFolder(uint8_t folder, uint8_t track)
{
    uint16_t param = (folder << 8) | track;

    // Send folder playback command
    sendCommand(0x0F, param);
    return;
}

void DFPlayer_stop(void) {
    sendCommand(0x16, 0x0000);

    return;
}