#ifndef USART_H_
#define USART_H_

#include "stdint.h"
#include "em_usart.h"

void USART_init(void);

void USART_newLine(void);
void USART_printChar(char s);
void USART_printString(char *s);
void USART_printInt(uint32_t d);
void USART_printHex(int32_t n, uint8_t d);

#endif /* USART_H_ */
