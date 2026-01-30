#ifndef RC522_H_
#define RC522_H_

#include "sl_spidrv_instances.h"
#include "em_gpio.h"

#define R 0x80
#define W 0x00



extern uint8_t arrayW[], arrayR[];

void RC522_read(uint8_t len);
void RC522_write(uint8_t len);
void RC522_setup();

#endif /* RC522_H_ */
