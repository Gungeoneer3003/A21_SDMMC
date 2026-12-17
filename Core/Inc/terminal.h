// terminal.h
#ifndef terminal_h
#define terminal_h

#include <stdint.h>

void Terminal_init(void);
void Terminal_sendByte(uint8_t data);
void Terminal_sendString(const char *str);

#endif 