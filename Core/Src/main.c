/* CPE 3160
 * Dr. John Oliver
 * Chris Amey
 * 15th December 2026
 *
 * A21 - SDMMC
 */

#include "terminal.h"
#include "sdmmc.h"

#define CLEAR_DISPLAY_LINES 50


int main(void)
{
    Terminal_init();

    for(int i = 0; i < CLEAR_DISPLAY_LINES; i++) 
        Terminal_sendString("\n");

    Terminal_sendString("Hello World!\r\n");
    Terminal_sendString("A21 - Terminal Test\r\n");

    SDMMC_init();

    return 0;
}
