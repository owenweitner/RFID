#include "usart.h"
#include "em_gpio.h"
#include "em_cmu.h"
#include "em_emu.h"
#include <stddef.h>

static const char hexTable[] = {'0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'};

void USART_init(void)
{
   USART_InitAsync_TypeDef usartInit = USART_INITASYNC_DEFAULT;   // 115200, 8N1; used for connection with TeraTerm
   CMU_ClockEnable(cmuClock_USART1, true);
   GPIO_PinModeSet(gpioPortA, 5, gpioModePushPull, 1);            // configure PA5 for TX
   GPIO_PinModeSet(gpioPortA, 6, gpioModeInputPull, 1);           // configure PA6 for RX
   GPIO_PinModeSet(gpioPortA, 7, gpioModePushPull, 1);            // configure PA7 for RTS
   GPIO_PinModeSet(gpioPortA, 8, gpioModeInputPull, 1);           // configure PA8 for CTS
   GPIO->USARTROUTE[1].TXROUTE = (gpioPortA << _GPIO_USART_TXROUTE_PORT_SHIFT) | (5 << _GPIO_USART_TXROUTE_PIN_SHIFT);
   GPIO->USARTROUTE[1].RXROUTE = (gpioPortA << _GPIO_USART_RXROUTE_PORT_SHIFT) | (6 << _GPIO_USART_RXROUTE_PIN_SHIFT);
   GPIO->USARTROUTE[1].ROUTEEN = GPIO_USART_ROUTEEN_RXPEN | GPIO_USART_ROUTEEN_TXPEN;
   USART_InitAsync(USART1, &usartInit);                           // configure and enable USART1
}

void USART_newLine(void)
{
	USART_Tx(USART1, 13);
	USART_Tx(USART1, 10);
	while (!(USART1->STATUS & USART_STATUS_TXC)) {}
}

void USART_printChar(char s)
{
	USART_Tx(USART1, s);
}

void USART_printString(char *s)
{
   uint8_t i;
   for (i=0; s[i]!=0; i++) {
      USART_Tx(USART1, s[i]);
   }
}

void USART_printInt(uint32_t d)				// outputs 32-bit unsigned number
{
	uint8_t rem[8];								// storage for digits
	int32_t i = 0;
	if (d < 10)
		USART_Tx(USART1, '0');					// print leading 0
	if (d == 0)
		USART_Tx(USART1, '0');					// handle special case d = 0
	else
	{
		do												// loop over all digits
		{
			rem[i++] = d % 10;					// compute digit
			d = d / 10;
		} while (d != 0);							// supress leading 0s
		for (i=i-1; i>=0; i--)					// print digits
			USART_Tx(USART1, rem[i] + '0');
	}
}

void USART_printHex(int32_t n, uint8_t d)	// print n in hex with d digits
{
	char rem[8];									// storage for digits
	int32_t i;

	for (i=0; i<d; i++) {
		rem[i] = hexTable[n & 0x0f];
		n >>= 4;
	}
	USART_Tx(USART1, '0');
	USART_Tx(USART1, 'x');
	for (i=d; i>0; i--)
		USART_Tx(USART1, rem[i-1]);
	while (!(USART1->STATUS & USART_STATUS_TXC)) {}
}

