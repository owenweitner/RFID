#include "PCD.h"
#include "PICC.h"
#include "sl_sleeptimer.h"
#include "usart.h"

void app_init(void)
{
	SPI_init();
	USART_init();
	sl_sleeptimer_delay_millisecond(500);	// power-up delay
	USART_printString("RFID module is powered up.\n\r");
	PCD_Init();										// init MFRC522
	sl_sleeptimer_delay_millisecond(50);	// after-init delay
	PCD_DumpVersionToSerial();					// show details of PCD - MFRC522 Card Reader details
	USART_printString("Scan PICC to see UID, SAK, type, and data blocks...\n\r");
}


void app_process_action(void)
{
	// Reset the loop if no new card present on the sensor/reader. This saves the entire process when idle.
	if (! PICC_IsNewCardPresent())
		return;

	// Select one of the cards
	if (! PICC_ReadCardSerial())
		return;

	// Dump debug info about the card; PICC_HaltA() is automatically called
  PICC_DumpToSerial(&(mfrc522.uid));
}
