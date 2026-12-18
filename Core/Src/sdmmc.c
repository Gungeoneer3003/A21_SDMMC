#include "sdmmc.h"

#include "stm32l476xx.h"
#include "stm32l4xx_hal.h"
#include "stm32l4xx_hal_gpio_ex.h"
#include "terminal.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <stdlib.h>
#include <stdbool.h>

#define CPU_CLOCK_HZ 4000000U
#define CPU_CYCLES_PER_MS (CPU_CLOCK_HZ / 1000U)
#define SDMMC_KERNEL_CLK_HZ 48000000U
#define SDMMC_PLL_N 24U
#define SDMMC_INIT_CLK_HZ 400000U
#define SDMMC_STARTUP_DELAY_MS 10U
#define SDMMC_RESET_DELAY_MS 10U
#define SDMMC_INIT_CLKDIV 158U
#define SDMMC_CMD_POLL_LIMIT 100000U
#define SDMMC_BLOCK_SIZE_EXP 9U
#define SDMMC_DATA_TIMEOUT_CYCLES 300000U
#define SDMMC_FIFO_WORD_BYTES 4U
#define SDMMC_READ_ERROR_MASK \
    (SDMMC_STA_DCRCFAIL | SDMMC_STA_DTIMEOUT | SDMMC_STA_RXOVERR)
#define SDMMC_DATA_POLL_LIMIT 100000U

#define SDMMC_TEST_BLOCK 100U

#define SDMMC_READ_COMPLETE_MASK \
    (SDMMC_STA_DATAEND | SDMMC_STA_DBCKEND)

#define SDMMC_WRITE_ERROR_MASK \
    (SDMMC_STA_DCRCFAIL | SDMMC_STA_DTIMEOUT | SDMMC_STA_TXUNDERR)
#define SDMMC_WRITE_COMPLETE_MASK \
    (SDMMC_STA_DATAEND | SDMMC_STA_DBCKEND)
#define SD_WRITE_SETTLE_DELAY_MS 25U

#define SD_CMD8_VOLTAGE_27_36V (1U << 8U)
#define SD_CMD8_CHECK_PATTERN 0xAAU
#define SD_CMD8_ARGUMENT \
    (SD_CMD8_VOLTAGE_27_36V | SD_CMD8_CHECK_PATTERN)
#define SD_CMD8_RESPONSE_MASK 0xFFFU
#define SD_CMD8_EXPECTED_RESPONSE SD_CMD8_ARGUMENT

#define SD_ACMD41_HCS (1U << 30U)
#define SD_ACMD41_VOLTAGE_MASK 0x00FF8000U
#define SD_ACMD41_ARGUMENT \
    (SD_ACMD41_HCS | SD_ACMD41_VOLTAGE_MASK)

#define SD_OCR_READY (1U << 31U)
#define SD_OCR_CCS (1U << 30U)

#define SD_R6_RCA_Pos 16U
#define SD_R6_ERROR_MASK 0xE000U

#define SD_R1_APP_CMD (1U << 5U)
#define SD_R1_ERROR_MASK 0xFDFFE008U
#define SD_R1_STATE_Pos 9U
#define SD_R1_STATE_MASK (0xFU << SD_R1_STATE_Pos)
#define SD_R1_READY_FOR_DATA (1U << 8U)

#define SD_STATE_TRANSFER 4U
#define SD_STATE_PROGRAMMING 7U
#define SD_ACMD6_4BIT 2U
#define SDMMC_BUS_WIDTH_4BIT 1U

#define SD_WRITE_RETRY_LIMIT 100U
#define SD_WRITE_RETRY_DELAY_MS 10U

#define SD_INIT_RETRY_LIMIT 100U
#define SD_INIT_RETRY_DELAY_MS 10U

// For later refactoring:
/*
#define SDMMC_FIRST_PC_PIN  8U
#define SDMMC_LAST_PC_PIN   12U
#define SDMMC_CMD_PIN       2U
#define SDMMC_AF            12U
#define GPIO_MODE_AF        2U
#define GPIO_FIELD_MASK     3U
#define GPIO_AF_MASK        15U
*/

// Enum's
typedef enum
{
    SD_CMD_GO_IDLE_STATE = 0,
    SD_CMD_ALL_SEND_CID = 2,
    SD_CMD_SEND_RELATIVE_ADDR = 3,
    SD_CMD_SELECT_CARD = 7,
    SD_CMD_SEND_IF_COND = 8,
    SD_CMD_SEND_CSD = 9,
    SD_CMD_SEND_STATUS = 13,
    SD_CMD_SET_BLOCKLEN = 16,
    SD_CMD_READ_SINGLE_BLOCK = 17,
    SD_CMD_WRITE_BLOCK = 24,
    SD_CMD_APP_CMD = 55
} SD_Command_t;

typedef enum
{
    SD_ACMD_SET_BUS_WIDTH = 6,
    SD_ACMD_SEND_OP_COND = 41
} SD_AppCommand_t;

typedef enum
{
    SD_RESP_NONE = 0b00,
    SD_RESP_SHORT = 0b01,
    SD_RESP_LONG = 0b11
} SD_Response_t;

// Function Prototypes
static void sdmmc_gpio(void);
static void sdmmc_clock(void);
static void sdmmc_peripheral(void);
static uint32_t sdmmc_sendCommand(
    SD_Command_t cmd,
    uint32_t arg,
    SD_Response_t response);
static bool sdmmc_initCard(void);
static bool sdmmc_initOperatingConditions(void);
static bool sdmmc_checkStatus(uint32_t status,
                              SD_Response_t response,
                              bool checkCRC);
static bool sdmmc_setBusWidth(void);

// Global variables
static bool sdmmc_blockAddressing = false;
static uint16_t sdmmc_rca = 0U;

void SDMMC_delay(uint32_t ms)
{
    // Disable SysTick
    SysTick->CTRL = 0;

    // Configure reload value
    SysTick->LOAD = (CPU_CYCLES_PER_MS * ms) - 1U;

    // Clear current counter value
    SysTick->VAL = 0;

    // Select processor clock and enable counter
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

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
    for (uint32_t pos = startMODER, i = 0; i < 5; pos += 2U, i++)
    {
        GPIOC->MODER &= ~(0x3U << pos);
        GPIOC->MODER |= (0b10 << pos);
    }

    GPIOD->MODER &= ~(GPIO_MODER_MODE2_Msk);
    GPIOD->MODER |= (0b10 << GPIO_MODER_MODE2_Pos);

    // Configure AFR
    uint32_t startAFR = GPIO_AFRH_AFSEL8_Pos;
    for (uint32_t pos = startAFR, i = 0; i < 5; pos += 4U, i++)
    {
        GPIOC->AFR[1] &= ~(0xFU << pos);
        GPIOC->AFR[1] |= (GPIO_AF12_SDMMC1 << pos);
    }

    GPIOD->AFR[0] &= ~(0xFU << GPIO_AFRL_AFSEL2_Pos);
    GPIOD->AFR[0] |= (GPIO_AF12_SDMMC1 << GPIO_AFRL_AFSEL2_Pos);

    // Configure OTYPER
    // Clear all of them for push pull
    for (uint32_t pos = 8; pos <= 12; pos++)
    {
        GPIOC->OTYPER &= ~(0x1U << pos);
    }

    GPIOD->OTYPER &= ~(0x1U << 2);

    // Configure PUPDR
    // Clear all of them as there's internal resistors
    uint32_t startPUPDR = GPIO_PUPDR_PUPD8_Pos;
    for (uint32_t pos = startPUPDR, i = 0; i < 5; pos += 2U, i++)
    {
        GPIOC->PUPDR &= ~(0x3U << pos);
    }

    GPIOD->PUPDR &= ~(0x3U << GPIO_PUPDR_PUPD2_Pos);

    // Enable 4 bit mode
    GPIOC->PUPDR |=
        (1U << GPIO_PUPDR_PUPD9_Pos) |
        (1U << GPIO_PUPDR_PUPD10_Pos) |
        (1U << GPIO_PUPDR_PUPD11_Pos);

    // Enable pull ups for CMD and DAT0 as a debug
    GPIOD->PUPDR |= (1U << GPIO_PUPDR_PUPD2_Pos);
    GPIOC->PUPDR |= (1U << GPIO_PUPDR_PUPD8_Pos);

    // Configure OSPEEDR
    // SDDMC is very high speed, so use high speed
    uint32_t startOSPEEDR = GPIO_OSPEEDER_OSPEEDR8;
    for (uint32_t mask = startOSPEEDR, i = 0; i < 5; mask <<= 2U, i++)
    {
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
    RCC->PLLSAI1CFGR |= (SDMMC_PLL_N << RCC_PLLSAI1CFGR_PLLSAI1N_Pos);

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
    SDMMC1->CLKCR = (SDMMC_INIT_CLKDIV << SDMMC_CLKCR_CLKDIV_Pos);

    // Set power control to power-on
    SDMMC1->POWER |= SDMMC_POWER_PWRCTRL;

    // Enable the card clock
    SDMMC1->CLKCR |= SDMMC_CLKCR_CLKEN;

    // Allow card startup clock cycles
    // Allow 2ms delay
    SDMMC_delay(SDMMC_STARTUP_DELAY_MS);

    return;
}

bool SDMMC_init(void)
{
    sdmmc_gpio();
    Terminal_sendString("SDMMC GPIO configured.\r\n");

    // Configure SDMMC clocks
    sdmmc_clock();
    Terminal_sendString("SDMMC Clock configured.\r\n");

    // Configure SDMMC peripheral
    sdmmc_peripheral();
    Terminal_sendString("SDMMC peripheral ready.\r\n");

    // Initialize microSD card
    return sdmmc_initCard();
}

static uint32_t sdmmc_sendCommand(
    SD_Command_t cmd,
    uint32_t arg,
    SD_Response_t response)
{
    // Log the command
    char cmdMsg[20];
    snprintf(cmdMsg, sizeof(cmdMsg), "Sending CMD %u...\r\n", (unsigned int)(cmd));
    Terminal_sendString(cmdMsg);

    // Clear previous command status flags
    uint32_t mask = SDMMC_ICR_CCRCFAILC |
                    SDMMC_ICR_CTIMEOUTC |
                    SDMMC_ICR_CMDRENDC |
                    SDMMC_ICR_CMDSENTC;
    SDMMC1->ICR = mask;

    // Load command argument
    SDMMC1->ARG = arg;

    // Configure and transmit command
    SDMMC1->CMD = (cmd << SDMMC_CMD_CMDINDEX_Pos) | (response << SDMMC_CMD_WAITRESP_Pos) | SDMMC_CMD_CPSMEN;

    uint32_t completionMask;
    if (response == SD_RESP_NONE)
    {
        completionMask = SDMMC_STA_CMDSENT;
    }
    else
    {
        completionMask = SDMMC_STA_CMDREND | SDMMC_STA_CCRCFAIL | SDMMC_STA_CTIMEOUT;
    }

    // Wait for command completion, but allow timeout
    uint32_t remaining = SDMMC_CMD_POLL_LIMIT;
    while (!(SDMMC1->STA & completionMask))
    {
        remaining--;

        if (remaining == 0U)
        {
            Terminal_sendString("CMD software timeout.\r\n");
            break;
        }
    }

    // Return status
    return SDMMC1->STA;
}

//**************************//
// SDMMC specific commands  //
//**************************//

static bool sdmmc_initCard(void)
{
    uint32_t status;

    status = sdmmc_sendCommand(
        SD_CMD_GO_IDLE_STATE,
        0U,
        SD_RESP_NONE);

    if (sdmmc_checkStatus(status, SD_RESP_NONE, false))
    {
        Terminal_sendString("CMD0 transmitted.\r\n");
    }
    else
    {
        Terminal_sendString("CMD0 failed.\r\n");
        return false;
    }

    SDMMC_delay(SDMMC_RESET_DELAY_MS);

    // CMD8 - Send interface condition
    status = sdmmc_sendCommand(
        SD_CMD_SEND_IF_COND,
        SD_CMD8_ARGUMENT,
        SD_RESP_SHORT);

    // Check the status of CMD8
    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD8 failed.\r\n");
        return false;
    }

    // Print the response
    uint32_t r7 = SDMMC1->RESP1;
    char responseMsg[48];

    snprintf(responseMsg, sizeof(responseMsg),
             "CMD8 response: 0x%08" PRIX32 "\r\n",
             r7);

    Terminal_sendString(responseMsg);

    // Command 8 was successful, so check the response
    if ((r7 & SD_CMD8_RESPONSE_MASK) == SD_CMD8_EXPECTED_RESPONSE)
    {
        Terminal_sendString("CMD8 verified successfully.\r\n");
    }
    else
    {
        Terminal_sendString("CMD8 response mismatch.\r\n");
        return false;
    }

    if (!sdmmc_initOperatingConditions())
    {
        Terminal_sendString("Operating conditions failed.\r\n");
        return false;
    }

    status = sdmmc_sendCommand(
        SD_CMD_ALL_SEND_CID,
        0U,
        SD_RESP_LONG);

    if (!sdmmc_checkStatus(status, SD_RESP_LONG, true))
    {
        Terminal_sendString("CMD2 failed.\r\n");
        return false;
    }

    static uint32_t sdmmc_cid[4];
    sdmmc_cid[0] = SDMMC1->RESP1;
    sdmmc_cid[1] = SDMMC1->RESP2;
    sdmmc_cid[2] = SDMMC1->RESP3;
    sdmmc_cid[3] = SDMMC1->RESP4;

    for (int i = 0; i < 4; i++)
    {
        snprintf(responseMsg, sizeof(responseMsg),
                 "CMD2 response %d: 0x%08" PRIX32 "\r\n",
                 i, sdmmc_cid[i]);

        Terminal_sendString(responseMsg);
    }

    // Send CMD3 command
    status = sdmmc_sendCommand(
        SD_CMD_SEND_RELATIVE_ADDR,
        0U,
        SD_RESP_SHORT);

    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD3 failed.\r\n");
        return false;
    }

    // Read response of CMD3
    uint32_t r6 = SDMMC1->RESP1;
    if (r6 & SD_R6_ERROR_MASK)
    {
        Terminal_sendString("CMD3: Card error.\r\n");
        return false;
    }
    sdmmc_rca = (uint16_t)(r6 >> 16);

    snprintf(responseMsg, sizeof(responseMsg),
             "CMD3 response: 0x%04" PRIX32 "\r\n",
             sdmmc_rca);

    Terminal_sendString(responseMsg);

    status = sdmmc_sendCommand(
        SD_CMD_SEND_CSD,
        ((uint32_t)sdmmc_rca << SD_R6_RCA_Pos),
        SD_RESP_LONG);

    if (!sdmmc_checkStatus(status, SD_RESP_LONG, true))
    {
        Terminal_sendString("CMD9 failed.\r\n");
        return false;
    }

    static uint32_t sdmmc_csd[4];

    sdmmc_csd[0] = SDMMC1->RESP1;
    sdmmc_csd[1] = SDMMC1->RESP2;
    sdmmc_csd[2] = SDMMC1->RESP3;
    sdmmc_csd[3] = SDMMC1->RESP4;

    Terminal_sendString("\n");
    for (int i = 0; i < 4; i++)
    {
        snprintf(responseMsg, sizeof(responseMsg),
                 "CMD9 response %d: 0x%08" PRIX32 "\r\n",
                 i, sdmmc_csd[i]);

        Terminal_sendString(responseMsg);
    }

    Terminal_sendString("\n");
    status = sdmmc_sendCommand(
        SD_CMD_SELECT_CARD,
        ((uint32_t)sdmmc_rca << SD_R6_RCA_Pos),
        SD_RESP_SHORT);

    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD7 failed.\r\n");
        return false;
    }

    uint32_t r1 = SDMMC1->RESP1;
    uint32_t cardState =
        (r1 & SD_R1_STATE_MASK) >> SD_R1_STATE_Pos;

    snprintf(responseMsg, sizeof(responseMsg),
             "CMD7 card state: %" PRIu32 "\r\n",
             cardState);

    Terminal_sendString(responseMsg);

    Terminal_sendString("\n");
    status = sdmmc_sendCommand(
        SD_CMD_SEND_STATUS,
        ((uint32_t)sdmmc_rca << SD_R6_RCA_Pos),
        SD_RESP_SHORT);

    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD13 failed.\r\n");
        return false;
    }

    r1 = SDMMC1->RESP1;
    cardState = (r1 & SD_R1_STATE_MASK) >> SD_R1_STATE_Pos;

    if (r1 & SD_R1_ERROR_MASK)
    {
        Terminal_sendString("Card status error.\r\n");
        return false;
    }

    snprintf(responseMsg, sizeof(responseMsg),
             "CMD13 Card State: %" PRIu32 "\r\n",
             cardState);

    Terminal_sendString(responseMsg);

    bool ready = (r1 & SD_R1_READY_FOR_DATA) != 0U;

    if (ready && cardState == SD_STATE_TRANSFER)
    {
        Terminal_sendString("Card ready for data transfers.\r\n");

        // if (!sdmmc_setBusWidth())
        // {
        //     Terminal_sendString("Bus configuration failed.\r\n");
        //     return;
        // }
        // Terminal_sendString("4-bit mode enabled.\r\n");

        // Do a small test
        if (!sdmmc_blockAddressing)
        {
            Terminal_sendString("CMD16 required.\r\n");
            return false;
        }

        return true;

        // static uint8_t writeBuffer[SDMMC_BLOCK_SIZE];
        // static uint8_t readBuffer[SDMMC_BLOCK_SIZE];

        // for (uint32_t i = 0U; i < SDMMC_BLOCK_SIZE; i++)
        // {
        //     writeBuffer[i] = (uint8_t)i;
        // }

        // // Persistent Read Test
        // if (sdmmc_readBlock(SDMMC_TEST_BLOCK, readBuffer))
        // {
        //     // Compare both buffers using memcmp()
        //     int copyStatus = memcmp(writeBuffer, readBuffer, SDMMC_BLOCK_SIZE);

        //     // Report whether they match
        //     if (copyStatus == 0)
        //     {

        //         Terminal_sendString("Persistent read successful!\r\n");
        //     }
        //     else
        //     {
        //         Terminal_sendString("Persistent read failed.\r\n");
        //     }
        // }

        // Write and Read Test
        // if (sdmmc_writeBlock(SDMMC_TEST_BLOCK, writeBuffer))
        // {
        //     Terminal_sendString("Block write successful!\r\n");

        //     if (sdmmc_readBlock(SDMMC_TEST_BLOCK, readBuffer))
        //     {
        //         // Compare both buffers using memcmp()
        //         int copyStatus = memcmp(writeBuffer, readBuffer, SDMMC_BLOCK_SIZE);

        //         // Report whether they match
        //         if (copyStatus == 0)
        //         {
        //             Terminal_sendString("Block write and read successful!.\r\n");
        //         }
        //         else
        //         {
        //             Terminal_sendString("Block write and read failed.\r\n");
        //         }
        //     }
        //     else
        //     {
        //         Terminal_sendString("Block read failed.\r\n");
        //     }
        // }
        // else
        // {
        //     Terminal_sendString("Block write failed.\r\n");
        // }

        // Read Block 0 Test
        // if (sdmmc_readBlock(0U, testBuffer))
        // {
        //     Terminal_sendString("Block read successful!\r\n");

        //     // Print first 4 bytes of buffer contents
        //     for (int i = 0; i < 32; i++)
        //     {
        //         snprintf(responseMsg, sizeof(responseMsg),
        //                  "0x%02X ",
        //                  (unsigned int)testBuffer[i]);

        //         Terminal_sendString(responseMsg);

        //         if (i % 4 == 3)
        //             Terminal_sendString("\r\n");
        //     }
        //     Terminal_sendString("\r\n");

        //     // Read the last four bytes since that will be a signature
        //     snprintf(responseMsg, sizeof(responseMsg),
        //              "0x%02X ",
        //              (unsigned int)testBuffer[510]);
        //     Terminal_sendString(responseMsg);

        //     snprintf(responseMsg, sizeof(responseMsg),
        //              "0x%02X ",
        //              (unsigned int)testBuffer[511]);
        //     Terminal_sendString(responseMsg);
        // }
        // else
        // {
        //     Terminal_sendString("Block read failed.\r\n");
        // }
    }

    Terminal_sendString("Card not ready.\r\n");
    return false;
}

static bool sdmmc_initOperatingConditions(void)
{
    uint32_t status;
    for (uint32_t attempt = 0;
         attempt < SD_INIT_RETRY_LIMIT;
         attempt++)
    {

        // Send CMD55
        status = sdmmc_sendCommand(
            SD_CMD_APP_CMD,
            0U,
            SD_RESP_SHORT);

        // Check the status of CMD55
        if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
        {
            Terminal_sendString("CMD55 failed.\r\n");
            return false;
        }

        // Read the R1 response
        uint32_t r1 = SDMMC1->RESP1;

        // Verify APP_CMD bit
        if (!(r1 & SD_R1_APP_CMD))
        {
            Terminal_sendString("CMD55: APP_CMD not set.\r\n");
            return false;
        }

        Terminal_sendString("CMD55 verified.\r\n");

        status = sdmmc_sendCommand(
            (SD_Command_t)SD_ACMD_SEND_OP_COND,
            SD_ACMD41_ARGUMENT,
            SD_RESP_SHORT);

        if (!sdmmc_checkStatus(status, SD_RESP_SHORT, false))
        {
            Terminal_sendString("ACMD failed.\r\n");
            return false;
        }

        uint32_t ocr = SDMMC1->RESP1;
        char responseMsg[48];

        snprintf(responseMsg, sizeof(responseMsg),
                 "ACMD41 OCR: 0x%08" PRIX32 "\r\n",
                 ocr);

        Terminal_sendString(responseMsg);

        if (ocr & SD_OCR_READY)
        {
            sdmmc_blockAddressing =
                (ocr & SD_OCR_CCS) != 0U;

            Terminal_sendString("SD card ready.\r\n");
            return true;
        }

        SDMMC_delay(SD_INIT_RETRY_DELAY_MS);
    }

    Terminal_sendString("Card initialization timeout.\r\n");
    return false;
}

static bool sdmmc_checkStatus(uint32_t status,
                              SD_Response_t response,
                              bool checkCRC)
{
    if (status & SDMMC_STA_CTIMEOUT)
    {
        Terminal_sendString("Response timeout.\r\n");
        return false;
    }

    if (checkCRC && (status & SDMMC_STA_CCRCFAIL))
    {
        Terminal_sendString("CRC error.\r\n");
        return false;
    }

    // status should vary depeneding on what's expected
    if (response == SD_RESP_NONE)
    {
        return (status & SDMMC_STA_CMDSENT) != 0U;
    }

    if (!checkCRC)
    {
        return (status & (SDMMC_STA_CMDREND |
                          SDMMC_STA_CCRCFAIL)) != 0U;
    }

    return (status & SDMMC_STA_CMDREND) != 0U;
}

static bool sdmmc_setBusWidth(void)
{
    uint32_t status;

    // Send CMD55 with RCA
    status = sdmmc_sendCommand(
        SD_CMD_APP_CMD,
        ((uint32_t)sdmmc_rca << SD_R6_RCA_Pos),
        SD_RESP_SHORT);

    // Validate command, R1 errors and APP_CMD bit
    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD55 failed.\r\n");
        return false;
    }

    uint32_t r1 = SDMMC1->RESP1;

    if (r1 & SD_R1_ERROR_MASK)
    {
        Terminal_sendString("CMD55 card error.\r\n");
        return false;
    }

    if (!(r1 & SD_R1_APP_CMD))
    {
        Terminal_sendString("APP_CMD not set.\r\n");
        return false;
    }

    // Send ACMD6
    status = sdmmc_sendCommand(
        (SD_Command_t)SD_ACMD_SET_BUS_WIDTH,
        SD_ACMD6_4BIT,
        SD_RESP_SHORT);

    // Validate command and R1 errors
    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("ACMD failed.\r\n");
        return false;
    }

    r1 = SDMMC1->RESP1;
    if (r1 & SD_R1_ERROR_MASK)
    {
        Terminal_sendString("Card programming error.\r\n");
        return false;
    }

    // Configure STM32 for 4-bit mode
    SDMMC1->CLKCR &= ~SDMMC_CLKCR_WIDBUS;

    SDMMC1->CLKCR |=
        (SDMMC_BUS_WIDTH_4BIT << SDMMC_CLKCR_WIDBUS_Pos);

    return true;
}

bool SDMMC_readBlock(uint32_t block,
                     uint8_t *buffer)
{
    SDMMC1->DCTRL = 0U;

    SDMMC1->ICR = SDMMC_ICR_DCRCFAILC |
                  SDMMC_ICR_DTIMEOUTC |
                  SDMMC_ICR_RXOVERRC |
                  SDMMC_ICR_DATAENDC |
                  SDMMC_ICR_DBCKENDC;

    SDMMC1->DTIMER = SDMMC_DATA_TIMEOUT_CYCLES;
    SDMMC1->DLEN = SDMMC_BLOCK_SIZE;

    SDMMC1->DCTRL =
        (SDMMC_BLOCK_SIZE_EXP << SDMMC_DCTRL_DBLOCKSIZE_Pos) | SDMMC_DCTRL_DTDIR | SDMMC_DCTRL_DTEN;

    // CMD17
    uint32_t address = sdmmc_blockAddressing
                           ? block
                           : (block * SDMMC_BLOCK_SIZE);

    Terminal_sendString("\n");
    uint32_t status = sdmmc_sendCommand(
        SD_CMD_READ_SINGLE_BLOCK,
        address,
        SD_RESP_SHORT);

    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD17 failed.\r\n");
        SDMMC1->DCTRL = 0;
        return false;
    }

    uint32_t r1 = SDMMC1->RESP1;

    if (r1 & SD_R1_ERROR_MASK)
    {
        SDMMC1->DCTRL = 0U;
        Terminal_sendString("Card read error.\r\n");
        return false;
    }

    // Read FIFO
    uint32_t bytesRead = 0U;
    uint32_t remaining = SDMMC_DATA_POLL_LIMIT;
    while (bytesRead < SDMMC_BLOCK_SIZE)
    {
        status = SDMMC1->STA;

        if (status & SDMMC_READ_ERROR_MASK)
        {
            SDMMC1->DCTRL = 0U;
            Terminal_sendString("Data read error.\r\n");
            return false;
        }

        if (status & SDMMC_STA_RXDAVL)
        {
            uint32_t word = SDMMC1->FIFO;

            memcpy(&buffer[bytesRead], &word,
                   SDMMC_FIFO_WORD_BYTES);

            bytesRead += SDMMC_FIFO_WORD_BYTES;
            remaining = SDMMC_DATA_POLL_LIMIT;
        }
        else
        {
            remaining--;

            if (remaining == 0U)
            {
                SDMMC1->DCTRL = 0U;
                Terminal_sendString("FIFO software timeout.\r\n");
                return false;
            }
        }
    }

    // Verify transfer status
    remaining = SDMMC_DATA_POLL_LIMIT;
    while (true)
    {
        status = SDMMC1->STA;

        if (status & SDMMC_READ_ERROR_MASK)
        {
            // Disable DPSM, report error and return false
            SDMMC1->DCTRL = 0U;
            Terminal_sendString("Data transfer error in reading block.");
            return false;
        }

        if ((status & SDMMC_READ_COMPLETE_MASK) == SDMMC_READ_COMPLETE_MASK)
        {
            break;
        }
        else
        {
            remaining--;

            if (remaining == 0U)
            {
                SDMMC1->DCTRL = 0U;
                Terminal_sendString("Transfer verification software timeout.\r\n");
                return false;
            }
        }
    }

    SDMMC1->DCTRL = 0U;

    SDMMC1->ICR = SDMMC_ICR_DATAENDC |
                  SDMMC_ICR_DBCKENDC;

    return true;
}

bool SDMMC_writeBlock(uint32_t block,
                      const uint8_t *buffer)
{
    SDMMC1->DCTRL = 0U;

    SDMMC1->ICR = SDMMC_ICR_DCRCFAILC |
                  SDMMC_ICR_DTIMEOUTC |
                  SDMMC_ICR_TXUNDERRC |
                  SDMMC_ICR_DATAENDC |
                  SDMMC_ICR_DBCKENDC;

    SDMMC1->DTIMER = SDMMC_DATA_TIMEOUT_CYCLES;
    SDMMC1->DLEN = SDMMC_BLOCK_SIZE;

    // Get address
    uint32_t address = sdmmc_blockAddressing
                           ? block
                           : (block * SDMMC_BLOCK_SIZE);

    // Send CMD24
    Terminal_sendString("\n");
    uint32_t status = sdmmc_sendCommand(
        SD_CMD_WRITE_BLOCK,
        address,
        SD_RESP_SHORT);

    if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
    {
        Terminal_sendString("CMD24 failed.\r\n");
        SDMMC1->DCTRL = 0;
        return false;
    }

    uint32_t r1 = SDMMC1->RESP1;
    if (r1 & SD_R1_ERROR_MASK)
    {
        SDMMC1->DCTRL = 0U;
        Terminal_sendString("Card write error.\r\n");
        return false;
    }

    // Configure and enable DPSM
    SDMMC1->DCTRL =
        (SDMMC_BLOCK_SIZE_EXP << SDMMC_DCTRL_DBLOCKSIZE_Pos) | SDMMC_DCTRL_DTEN;

    // Write data to FIFO
    uint32_t bytesWritten = 0U;
    uint32_t remaining = SDMMC_DATA_POLL_LIMIT;

    while (bytesWritten < SDMMC_BLOCK_SIZE)
    {
        status = SDMMC1->STA;

        if (status & SDMMC_WRITE_ERROR_MASK)
        {

            char msg[48];

            snprintf(msg, sizeof(msg),
                     "STA: 0x%08" PRIX32 "\r\n", status);

            Terminal_sendString(msg);

            SDMMC1->DCTRL = 0U;
            Terminal_sendString("Data write error.\r\n");
            return false;
        }

        if (!(status & SDMMC_STA_TXFIFOF))
        {
            uint32_t word;

            memcpy(&word, &buffer[bytesWritten],
                   SDMMC_FIFO_WORD_BYTES);

            SDMMC1->FIFO = word;

            // Increment bytesWritten
            bytesWritten += SDMMC_FIFO_WORD_BYTES;

            // Reset software timeout
            remaining = SDMMC_DATA_POLL_LIMIT;
        }
        else
        {
            remaining--;

            if (remaining == 0U)
            {
                SDMMC1->DCTRL = 0U;
                Terminal_sendString("FIFO software timeout.\r\n");
                return false;
            }
        }
    }

    // Verify transfer completion
    remaining = SDMMC_DATA_POLL_LIMIT;

    while (true)
    {
        status = SDMMC1->STA;

        if (status & SDMMC_WRITE_ERROR_MASK)
        {
            char msg[48];

            snprintf(msg, sizeof(msg),
                     "STA: 0x%08" PRIX32 "\r\n", status);

            Terminal_sendString(msg);

            // Disable DPSM, report error and return false
            SDMMC1->DCTRL = 0U;
            Terminal_sendString("Data transfer error in writing block.\n");
            return false;
        }

        if ((status & SDMMC_WRITE_COMPLETE_MASK) == SDMMC_WRITE_COMPLETE_MASK)
        {
            break;
        }
        else
        {
            remaining--;

            if (remaining == 0U)
            {
                SDMMC1->DCTRL = 0U;
                Terminal_sendString("Transfer verification software timeout.\r\n");
                return false;
            }
        }
    }

    // Disable DPSM and clear flags
    SDMMC1->DCTRL = 0U;

    SDMMC1->ICR = SDMMC_ICR_DATAENDC |
                  SDMMC_ICR_DBCKENDC;

    // Poll CMD13 until programming completes
    SDMMC_delay(SD_WRITE_SETTLE_DELAY_MS);
    for (uint32_t attempt = 0U;
         attempt < SD_WRITE_RETRY_LIMIT;
         attempt++)
    {
        status = sdmmc_sendCommand(
            SD_CMD_SEND_STATUS,
            ((uint32_t)sdmmc_rca << SD_R6_RCA_Pos),
            SD_RESP_SHORT);

        if (status & SDMMC_STA_CTIMEOUT)
        {
            Terminal_sendString("CMD13 timeout. Retrying...\r\n");
            SDMMC_delay(SD_WRITE_RETRY_DELAY_MS);

            continue;
        }

        // Check command status
        if (!sdmmc_checkStatus(status, SD_RESP_SHORT, true))
        {
            Terminal_sendString("CMD13 failed.\r\n");
            return false;
        }

        r1 = SDMMC1->RESP1;

        // Check R1 error bits
        if (r1 & SD_R1_ERROR_MASK)
        {
            Terminal_sendString("Card programming error.\r\n");
            return false;
        }

        uint32_t cardState =
            (r1 & SD_R1_STATE_MASK) >> SD_R1_STATE_Pos;

        bool ready = (r1 & SD_R1_READY_FOR_DATA) != 0U;

        // Check whether programming has completed
        if (ready && cardState == SD_STATE_TRANSFER)
        {
            Terminal_sendString("Card programming successful.\n");
            return true;
        }

        SDMMC_delay(SD_WRITE_RETRY_DELAY_MS);
    }

    Terminal_sendString("Card programming timeout.\r\n");
    return false;
}