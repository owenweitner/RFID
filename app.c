#include "RC522.h"
#include "sl_sleeptimer.h"
#include "em_gpio.h"
#include "gpiointerrupt.h"

#define RST_PORT  gpioPortC
#define RST_PIN   6
#define IRQ_PORT  gpioPortB
#define IRQ_PIN   0

static void IRQ_Callback(uint8_t intNo);

/***************************************************************************//**
 * Initialize application.
 ******************************************************************************/
void app_init(void)
{
  GPIO_PinModeSet(RST_PORT, RST_PIN, gpioModePushPull, 1);
  GPIO_PinModeSet(IRQ_PORT, IRQ_PIN, gpioModeInputPullFilter, 1);
  GPIO_ExtIntConfig(IRQ_PORT, IRQ_PIN, IRQ_PIN, false, true, true);
  GPIOINT_CallbackRegister(IRQ_PIN, IRQ_Callback);
  RC522_setup();
}

/***************************************************************************//**
 * App ticking function.
 ******************************************************************************/
void app_process_action(void)
{
}

static void IRQ_Callback(uint8_t intNo)
{
  if (intNo == IRQ_PIN) {

  }
}
