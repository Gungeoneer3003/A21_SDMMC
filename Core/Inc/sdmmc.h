// terminal.h
#ifndef sdmmc_h
#define sdmmc_h

#include <stdint.h>

void SDMMC_init(void);
void SDMMC_writeString(const char* str);
void SDMMC_readString(char* buffer, uint32_t length); 

#endif 