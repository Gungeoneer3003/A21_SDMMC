// terminal.h
#ifndef sdmmc_h
#define sdmmc_h

#include <stdint.h>
#include <stdbool.h>
#define SDMMC_BLOCK_SIZE 512U

bool SDMMC_init(void);
bool SDMMC_readBlock(uint32_t block,
                     uint8_t *buffer);
bool SDMMC_writeBlock(uint32_t block,
                      const uint8_t *buffer);
void SDMMC_delay(uint32_t ms);

#endif 