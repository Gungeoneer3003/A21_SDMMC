/* CPE 3160
 * Dr. John Oliver
 * Chris Amey
 * 15th December 2026
 *
 * A21 - SDMMC
 */

#include <terminal.h>

int main(void)
{
    Terminal_init();

    Terminal_sendString("Hello World!\r\n");
    Terminal_sendString("A21 - Terminal Test\r\n");

    return 0;
}
