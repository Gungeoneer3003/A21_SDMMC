// rng.h
#ifndef rng_h
#define rng_h

#include <stdint.h>

void RNG_init(void);
uint32_t RNG_getNumber(void);
char* RNG_getString(uint32_t randNum);

#endif 