#include "RC522.h"

#define CS_PORT    X
#define CS_PIN     X

uint8_t arrayW[10];
uint8_t arrayR[10];
uint8_t readBuffer[16];

void RC522_read(uint8_t len)
{
  set_CS_low();
  //Send n Address bytes
  //Address byte = 1 XXXXXX 0
  SPIDRV_MTransferB(sl_spidrv_mikroe_handle, arrayW, arrayR, len);
  SPIDRV_SReceiveB(sl_spidrv_mikroe_handle, &readBuffer, len, 200);
  set_CS_high();
}

void RC522_write(uint8_t len)
{
  set_CS_low();
  //Send Address byte followed by n data bytes
  //Address byte = 0 XXXXXX 0
  SPIDRV_MTransmitB(sl_spidrv_mikroe_handle, arrayW, len);
  set_CS_high();
}

void RC522_setup()
{
  //Initializes CS PIN
  GPIO_PinModeSet(CS_PORT, CS_PIN, gpioModePushPull, 1);

  //Setup Interrupts
  arrayW[0] = 0x02 << 1;
  arrayW[1] = 0b01000000; //Allows only Transmitter interrupt request
  RC522_write(2);
}

static void set_CS_high(){
  GPIO_PinOutSet(CS_PORT, CS_PIN);
}

static void set_CS_low(){
  GPIO_PinOutClear(CS_PORT, CS_PIN);
}
