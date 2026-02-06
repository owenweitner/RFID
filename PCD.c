#include "PCD.h"
#include "MFRC522_fw_ref.h"
#include "usart.h"
#include "em_usart.h"
#include "em_cmu.h"
#include "em_emu.h"
#include "sl_sleeptimer.h"
#include "em_ldma.h"

uint8_t FIFO_buffer[65];
static uint8_t FIFO_addr = FIFODataReg | 0x80;
static LDMA_Descriptor_t spiRxLoop =   LDMA_DESCRIPTOR_SINGLE_P2M_BYTE(&(USART0->RXDATA), FIFO_buffer, 64);
static LDMA_Descriptor_t spiTxLoop = 	LDMA_DESCRIPTOR_SINGLE_M2P_BYTE(FIFO_buffer, &(USART0->TXDATA), 64);
static LDMA_Descriptor_t spiRxTxLoop = LDMA_DESCRIPTOR_SINGLE_M2P_BYTE(&FIFO_addr, &(USART0->TXDATA), 64);
static LDMA_TransferCfg_t spiTx =   	LDMA_TRANSFER_CFG_PERIPHERAL(ldmaPeripheralSignal_USART0_TXBL);
static LDMA_TransferCfg_t spiRx =   	LDMA_TRANSFER_CFG_PERIPHERAL(ldmaPeripheralSignal_USART0_RXDATAV);
static uint8_t transferComplete;

void SPI_init(void)
{
	CMU_ClockEnable(cmuClock_USART0, true);
	GPIO_PinModeSet(gpioPortC, 0, gpioModePushPull, 1);	// configure PC0 for output (CS)
	GPIO_PinModeSet(gpioPortC, 1, gpioModePushPull, 0);	// configure PC1 for output (SLCK)
	GPIO_PinModeSet(gpioPortC, 2, gpioModePushPull, 0);	// configure PC2 for output (MOSI)
	GPIO_PinModeSet(gpioPortC, 3, gpioModeInput, 0);		// configure PC3 for input  (MISO)

	GPIO->USARTROUTE[0].CSROUTE =  gpioPortC | (0 << _GPIO_USART_CSROUTE_PIN_SHIFT);
	GPIO->USARTROUTE[0].CLKROUTE = gpioPortC | (1 << _GPIO_USART_CLKROUTE_PIN_SHIFT);
	GPIO->USARTROUTE[0].TXROUTE =  gpioPortC | (2 << _GPIO_USART_TXROUTE_PIN_SHIFT);
	GPIO->USARTROUTE[0].RXROUTE =  gpioPortC | (3 << _GPIO_USART_RXROUTE_PIN_SHIFT);
	GPIO->USARTROUTE[0].ROUTEEN = GPIO_USART_ROUTEEN_RXPEN + GPIO_USART_ROUTEEN_TXPEN +
			GPIO_USART_ROUTEEN_CLKPEN + GPIO_USART_ROUTEEN_CSPEN;

	USART_InitSync_TypeDef spiInit = USART_INITSYNC_DEFAULT;
	spiInit.baudrate = 1000000;
	spiInit.master = true;
	spiInit.msbf = true;
	spiInit.autoCsEnable = true;
	spiInit.autoCsSetup = 5;
	spiInit.autoCsHold = 5;
	USART_InitSync(USART0, &spiInit);

	LDMA_Init_t init = LDMA_INIT_DEFAULT;									// LDMA configuration
	LDMA_Init(&init);
	spiRxTxLoop.xfer.doneIfs = true;
	spiRxTxLoop.xfer.srcInc = ldmaCtrlSrcIncNone;
	spiRxLoop.xfer.doneIfs = true;
	spiTxLoop.xfer.doneIfs = true;
}

void LDMA_IRQHandler(void)
{
	uint32_t pending;
	pending = LDMA_IntGet();				// Read interrupt source
	LDMA_IntClear(pending);					// Clear interrupts

//	if (pending & 1) 							// EUART transfer is over
//		RTS_SET;
	if (pending & 2)							// SPI transfer is over
		transferComplete = 1;
}

/**
 * Writes a byte to the specified register in the MFRC522 chip.
 * The interface is described in the datasheet section 8.1.2.
 */

void PCD_WriteRegister(uint8_t reg, uint8_t value)
{
	while (!(USART0->STATUS & USART_STATUS_TXBL)) {}
	USART0->TXDATA = reg;
	USART0->TXDATA = value;
	while (!(USART0->STATUS & USART_STATUS_TXC)) {}
}

/**
 * Writes a number of bytes to the specified register in the MFRC522 chip.
 * The interface is described in the datasheet section 8.1.2.
 */
void PCD_WriteRegisters(uint8_t reg, uint8_t count, uint8_t* values)
{
	spiTxLoop.xfer.srcAddr = (uint32_t)values;
	spiTxLoop.xfer.xferCnt = count-1;
	transferComplete = 0;
	USART_Tx(USART0, reg);
	LDMA_StartTransfer(1, &spiTx, &spiTxLoop);
	while (!transferComplete) {
		EMU_EnterEM1();
	}
	sl_sleeptimer_delay_millisecond(1);
}

/**
 * Reads a byte from the specified register in the MFRC522 chip.
 * The interface is described in the datasheet section 8.1.2.
 */
uint8_t PCD_ReadRegister(uint8_t reg)
{
	USART0->CMD = USART_CMD_CLEARRX;
	while (!(USART0->STATUS & USART_STATUS_TXBL)) {}
	USART0->TXDATA = reg | 0x80;
	USART0->TXDATA = 0;
	while (!(USART0->STATUS & USART_STATUS_TXC)) {}
	while (!(USART0->STATUS & USART_STATUS_RXFULL)) {}
	return (USART0->RXDOUBLE) >> 8;
}

/**
 * Reads a number of bytes from the specified register in the MFRC522 chip.
 * The interface is described in the datasheet section 8.1.2.
 */
void PCD_ReadFIFO(uint8_t count, uint8_t rxAlign)
{
	(void) rxAlign;

	spiRxLoop.xfer.xferCnt = count;
	spiRxTxLoop.xfer.xferCnt = count;

	transferComplete = 0;
	USART0->CMD = USART_CMD_CLEARRX;
	LDMA_StartTransfer(1, &spiRx, &spiRxLoop);
	LDMA_StartTransfer(0, &spiTx, &spiRxTxLoop);
	while (!transferComplete) {
		EMU_EnterEM1();
	}
	sl_sleeptimer_delay_millisecond(1);
}

/**
 * Sets the bits given in mask in register reg.
 */
void PCD_SetRegisterBitMask(uint8_t reg, uint8_t mask)
{
	uint8_t tmp;
	tmp = PCD_ReadRegister(reg);
	PCD_WriteRegister(reg, tmp | mask);
}

/**
 * Clears the bits given in mask from register reg.
 */
void PCD_ClearRegisterBitMask(uint8_t reg, uint8_t mask)
{
	uint8_t tmp;
	tmp = PCD_ReadRegister(reg);
	PCD_WriteRegister(reg, tmp & (~mask));
}

/**
 * Turns the antenna on by enabling pins TX1 and TX2.
 * After a reset these pins are disabled.
 */
void PCD_AntennaOn(void)
{
	uint8_t value = PCD_ReadRegister(TxControlReg);
	if ((value & 0x03) != 0x03)
		PCD_WriteRegister(TxControlReg, value | 0x03);
}

/**
 * Turns the antenna off by disabling pins TX1 and TX2.
 */
void PCD_AntennaOff(void)
{
	PCD_ClearRegisterBitMask(TxControlReg, 0x03);
}

/**
 * Initializes the MFRC522 chip.
 */
void PCD_Init(void)
{
	GPIO_PinOutClear(RST_PORT, RST_PIN);
	sl_sleeptimer_delay_millisecond(50);
	GPIO_PinOutSet(RST_PORT, RST_PIN);

	PCD_WriteRegister(TxModeReg, 0x00);			// Reset baud rates
	PCD_WriteRegister(RxModeReg, 0x00);

	PCD_WriteRegister(ModWidthReg, 0x26);		// Reset ModWidthReg

	// When communicating with a PICC we need a timeout if something goes wrong.
	// f_timer = 13.56 MHz / (2*TPreScaler+1) where TPreScaler = [TPrescaler_Hi:TPrescaler_Lo].
	// TPrescaler_Hi are the four low bits in TModeReg. TPrescaler_Lo is TPrescalerReg.
	PCD_WriteRegister(TModeReg, 0x80);			// TAuto=1; timer starts automatically at the end of the transmission in all communication modes at all speeds
	PCD_WriteRegister(TPrescalerReg, 0xA9);	// TPreScaler = TModeReg[3..0]:TPrescalerReg, ie 0x0A9 = 169 => f_timer=40kHz, ie a timer period of 25μs.
	PCD_WriteRegister(TReloadRegH, 0x03);		// Reload timer with 0x3E8 = 1000, ie 25ms before timeout.
	PCD_WriteRegister(TReloadRegL, 0xE8);

	PCD_WriteRegister(TxASKReg, 0x40);			// Default 0x00. Force a 100 % ASK modulation independent of the ModGsPReg register setting
	PCD_WriteRegister(ModeReg, 0x3D);			// Default 0x3F. Set the preset value for the CRC coprocessor for the CalcCRC command to 0x6363 (ISO 14443-3 part 6.2.4)
	PCD_AntennaOn();									// Enable the antenna driver pins TX1 and TX2 (they were disabled by the reset)
}

/**
 * Performs a soft reset on the MFRC522 chip and waits for it to be ready again.
 */
void PCD_Reset(void)
{
	PCD_WriteRegister(CommandReg, PCD_SoftReset);	// Issue the SoftReset command.
	uint8_t count = 0;
	do {
		sl_sleeptimer_delay_millisecond(50);	// Wait for the PowerDown bit in CommandReg to be cleared (max 3x50ms)
	} while ((PCD_ReadRegister(CommandReg) & (1 << 4)) && (++count) < 3);
}

/**
 * Dumps debug info about the connected PCD to Serial.
 * Shows all known firmware versions
 */
void PCD_DumpVersionToSerial(void) 				// Get the MFRC522 firmware version
{
	uint8_t v = PCD_ReadRegister(VersionReg);
	USART_printString("Firmware Version: ");
	USART_printHex(v, 2);
	switch(v) {											// Lookup which version
		case 0x88: USART_printString(" = (clone)\n\r");  break;
		case 0x90: USART_printString(" = v0.0\n\r");     break;
		case 0x91: USART_printString(" = v1.0\n\r");     break;
		case 0x92: USART_printString(" = v2.0\n\r");     break;
		case 0x12: USART_printString(" = counterfeit chip\n\r");     break;
		default:   USART_printString(" = (unknown)\n\r");
	}

	if ((v == 0x00) || (v == 0xFF))				// When 0x00 or 0xFF is returned, communication probably failed
		USART_printString("WARNING: Communication failure, is the MFRC522 properly connected?\n\r");
}

/**
 * Get the current MFRC522 Receiver Gain (RxGain[2:0]) value.
 * See 9.3.3.6 / table 98 in http://www.nxp.com/documents/data_sheet/MFRC522.pdf
 * NOTE: Return value scrubbed with (0x07<<4)=01110000b as RCFfgReg may use reserved bits.
 * @return Value of the RxGain, scrubbed to the 3 bits used.
 */
uint8_t PCD_GetAntennaGain(void)
{
	return PCD_ReadRegister(RFCfgReg) & (0x07<<4);
}

/**
 * Set the MFRC522 Receiver Gain (RxGain) to value specified by given mask.
 * See 9.3.3.6 / table 98 in http://www.nxp.com/documents/data_sheet/MFRC522.pdf
 * NOTE: Given mask is scrubbed with (0x07<<4)=01110000b as RCFfgReg may use reserved bits.
 */
void PCD_SetAntennaGain(uint8_t mask)
{
	if (PCD_GetAntennaGain() != mask) {								// only bother if there is a change
		PCD_ClearRegisterBitMask(RFCfgReg, (0x07<<4));			// clear needed to allow 000 pattern
		PCD_SetRegisterBitMask(RFCfgReg, mask & (0x07<<4));	// only set RxGain[2:0] bits
	}
}

/**
 * Performs a self-test of the MFRC522
 * See 16.1.1 in http://www.nxp.com/documents/data_sheet/MFRC522.pdf
 *
 * @return Whether or not the test passed. Or false if no firmware reference is available.
 */
bool PCD_PerformSelfTest(void)
{
	// This follows directly the steps outlined in 16.1.1
	// 1. Perform a soft reset.
	PCD_Reset();

	// 2. Clear the internal buffer by writing 25 bytes of 00h
	for (uint8_t i=0; i<25; i++)
		FIFO_buffer[i] = 0;
	PCD_WriteRegister(FIFOLevelReg, 0x80);					// flush the FIFO buffer
	PCD_WriteRegisters(FIFODataReg, 25, FIFO_buffer);	// write 25 bytes of 00h to FIFO
	PCD_WriteRegister(CommandReg, PCD_Mem);				// transfer to internal buffer

	// 3. Enable self-test
	PCD_WriteRegister(AutoTestReg, 0x09);

	// 4. Write 00h to FIFO buffer
	PCD_WriteRegister(FIFODataReg, 0x00);

	// 5. Start self-test by issuing the CalcCRC command
	PCD_WriteRegister(CommandReg, PCD_CalcCRC);

	// 6. Wait for self-test to complete
	uint8_t n;
	for (uint8_t i = 0; i < 0xFF; i++) {
		// The datasheet does not specify exact completion condition except
		// that FIFO buffer should contain 64 bytes.
		// While selftest is initiated by CalcCRC command
		// it behaves differently from normal CRC computation,
		// so one can't reliably use DivIrqReg to check for completion.
		// It is reported that some devices does not trigger CRCIRq flag
		// during selftest.
		n = PCD_ReadRegister(FIFOLevelReg);
		if (n >= 64) {
			break;
		}
	}
	PCD_WriteRegister(CommandReg, PCD_Idle);		// Stop calculating CRC for new content in the FIFO.

	// 7. Read out resulting 64 bytes from the FIFO buffer.
	PCD_ReadFIFO(64, 0);

	// Auto self-test done
	// Reset AutoTestReg register to be 0 again. Required for normal operation.
	PCD_WriteRegister(AutoTestReg, 0x00);

	// Determine firmware version (see section 9.3.4.8 in spec)
	uint8_t version = PCD_ReadRegister(VersionReg);

	// Pick the appropriate reference values
	const uint8_t *reference;
	switch (version) {
		case 0x88:	// Fudan Semiconductor FM17522 clone
			reference = FM17522_firmware_reference;
			break;
		case 0x90:	// Version 0.0
			reference = MFRC522_firmware_referenceV0_0;
			break;
		case 0x91:	// Version 1.0
			reference = MFRC522_firmware_referenceV1_0;
			break;
		case 0x92:	// Version 2.0
			reference = MFRC522_firmware_referenceV2_0;
			break;
		default:	// Unknown version
			return false; // abort test
	}

	for (uint8_t i = 0; i < 8; i++) {
		for (uint8_t j=0; j<8; j++) {
			USART_printHex(FIFO_buffer[i*8+j+1], 2);
			USART_Tx(USART1, ',');
			USART_Tx(USART1, ' ');
		}
		USART_newLine();
	}

	// Verify that the results match up to our expectations
	for (uint8_t i = 0; i < 64; i++) {
		if (FIFO_buffer[i+1] != reference[i])
			return false;
	}

	// 8. Perform a re-init, because PCD does not work after test.
	// Reset does not work as expected.
	// "Auto self-test done" does not work as expected.
	PCD_Init();

	// Test passed; all is good.
	return true;
}

enum StatusCode PCD_TransceiveData(  uint8_t *sendData,   ///< Pointer to the data to transfer to the FIFO.
                         uint8_t sendLen,   ///< Number of bytes to transfer to the FIFO.
                         uint8_t *backData,   ///< nullptr or pointer to buffer if data should be read back after executing the command.
                         uint8_t *backLen,    ///< In: Max number of bytes to write to *backData. Out: The number of bytes returned.
                         uint8_t *validBits,  ///< In/Out: The number of valid bits in the last byte. 0 for 8 valid bits. Default nullptr.
                         uint8_t rxAlign,   ///< In: Defines the bit position in backData[0] for the first bit received. Default 0.
                         bool checkCRC   ///< In: True => The last two bytes of the response is assumed to be a CRC_A that must be validated.
                 ) {
  uint8_t waitIRq = 0x30;    // RxIRq and IdleIRq
  return PCD_CommunicateWithPICC(PCD_Transceive, waitIRq, sendData, sendLen, backData, backLen, validBits, rxAlign, checkCRC);
} // End PCD_TransceiveData()


enum StatusCode PCD_CommunicateWithPICC( uint8_t command,   ///< The command to execute. One of the PCD_Command enums.
                           uint8_t waitIRq,   ///< The bits in the ComIrqReg register that signals successful completion of the command.
                           uint8_t *sendData,   ///< Pointer to the data to transfer to the FIFO.
                           uint8_t sendLen,   ///< Number of bytes to transfer to the FIFO.
                           uint8_t *backData,   ///< nullptr or pointer to buffer if data should be read back after executing the command.
                           uint8_t *backLen,    ///< In: Max number of bytes to write to *backData. Out: The number of bytes returned.
                           uint8_t *validBits,  ///< In/Out: The number of valid bits in the last byte. 0 for 8 valid bits.
                           uint8_t rxAlign,   ///< In: Defines the bit position in backData[0] for the first bit received. Default 0.
                           bool checkCRC   ///< In: True => The last two bytes of the response is assumed to be a CRC_A that must be validated.
                   ) {
  // Prepare values for BitFramingReg
  uint8_t txLastBits = validBits ? *validBits : 0;
  uint8_t bitFraming = (rxAlign << 4) + txLastBits;    // RxAlign = BitFramingReg[6..4]. TxLastBits = BitFramingReg[2..0]

  PCD_WriteRegister(CommandReg, PCD_Idle);      // Stop any active command.
  PCD_WriteRegister(ComIrqReg, 0x7F);         // Clear all seven interrupt request bits
  PCD_WriteRegister(FIFOLevelReg, 0x80);        // FlushBuffer = 1, FIFO initialization
  PCD_WriteRegisters(FIFODataReg, sendLen, sendData);  // Write sendData to the FIFO
  PCD_WriteRegister(BitFramingReg, bitFraming);   // Bit adjustments
  PCD_WriteRegister(CommandReg, command);       // Execute the command
  if (command == PCD_Transceive) {
    PCD_SetRegisterBitMask(BitFramingReg, 0x80);  // StartSend=1, transmission of data starts
  }

  // In PCD_Init() we set the TAuto flag in TModeReg. This means the timer
  // automatically starts when the PCD stops transmitting.
  //
  // Wait here for the command to complete. The bits specified in the
  // `waitIRq` parameter define what bits constitute a completed command.
  // When they are set in the ComIrqReg register, then the command is
  // considered complete. If the command is not indicated as complete in
  // ~36ms, then consider the command as timed out.
  const uint32_t deadline = millis() + 36;
  bool completed = false;

  do {
      uint8_t n = PCD_ReadRegister(ComIrqReg); // ComIrqReg[7..0] bits are: Set1 TxIRq RxIRq IdleIRq HiAlertIRq LoAlertIRq ErrIRq TimerIRq
    if (n & waitIRq) {          // One of the interrupts that signal success has been set.
      completed = true;
      break;
    }
    if (n & 0x01) {           // Timer interrupt - nothing received in 25ms
      return STATUS_TIMEOUT;
    }
    yield();
  }
  while ((uint32_t) (millis()) < deadline);

  // 36ms and nothing happened. Communication with the MFRC522 might be down.
  if (!completed) {
    return STATUS_TIMEOUT;
  }

  // Stop now if any errors except collisions were detected.
  uint8_t errorRegValue = PCD_ReadRegister(ErrorReg); // ErrorReg[7..0] bits are: WrErr TempErr reserved BufferOvfl CollErr CRCErr ParityErr ProtocolErr
  if (errorRegValue & 0x13) {  // BufferOvfl ParityErr ProtocolErr
    return STATUS_ERROR;
  }

  uint8_t _validBits = 0;

  // If the caller wants data back, get it from the MFRC522.
  if (backData && backLen) {
      uint8_t n = PCD_ReadRegister(FIFOLevelReg);  // Number of bytes in the FIFO
    if (n > *backLen) {
      return STATUS_NO_ROOM;
    }
    *backLen = n;                     // Number of bytes returned
    PCD_ReadFIFO(n, rxAlign);  // Get received data from FIFO MAY NOT CURRENTLY BE STORED
    _validBits = PCD_ReadRegister(ControlReg) & 0x07;   // RxLastBits[2:0] indicates the number of valid bits in the last received byte. If this value is 000b, the whole byte is valid.
    if (validBits) {
      *validBits = _validBits;
    }
  }

  // Tell about collisions
  if (errorRegValue & 0x08) {   // CollErr
    return STATUS_COLLISION;
  }

  // Perform CRC_A validation if requested.
  if (backData && backLen && checkCRC) {
    // In this case a MIFARE Classic NAK is not OK.
    if (*backLen == 1 && _validBits == 4) {
      return STATUS_MIFARE_NACK;
    }
    // We need at least the CRC_A value and all 8 bits of the last byte must be received.
    if (*backLen < 2 || _validBits != 0) {
      return STATUS_CRC_WRONG;
    }
    // Verify CRC_A - do our own calculation and store the control in controlBuffer.
    uint8_t controlBuffer[2];
    enum StatusCode status = PCD_CalculateCRC(&backData[0], *backLen - 2, &controlBuffer[0]);
    if (status != STATUS_OK) {
      return status;
    }
    if ((backData[*backLen - 2] != controlBuffer[0]) || (backData[*backLen - 1] != controlBuffer[1])) {
      return STATUS_CRC_WRONG;
    }
  }

  return STATUS_OK;
} // End PCD_CommunicateWithPICC()

enum StatusCode PCD_CalculateCRC(  uint8_t *data,   ///< In: Pointer to the data to transfer to the FIFO for CRC calculation.
                                   uint8_t length,  ///< In: The number of bytes to transfer.
                                   uint8_t *result  ///< Out: Pointer to result buffer. Result is written to result[0..1], low byte first.
           ) {
  PCD_WriteRegister(CommandReg, PCD_Idle);    // Stop any active command.
  PCD_WriteRegister(DivIrqReg, 0x04);       // Clear the CRCIRq interrupt request bit
  PCD_WriteRegister(FIFOLevelReg, 0x80);      // FlushBuffer = 1, FIFO initialization
  PCD_WriteRegisters(FIFODataReg, length, data); // Write data to the FIFO
  PCD_WriteRegister(CommandReg, PCD_CalcCRC);   // Start the calculation

  // Wait for the CRC calculation to complete. Check for the register to
  // indicate that the CRC calculation is complete in a loop. If the
  // calculation is not indicated as complete in ~90ms, then time out
  // the operation.
  const uint32_t deadline = millis() + 89;

  do {
    // DivIrqReg[7..0] bits are: Set2 reserved reserved MfinActIRq reserved CRCIRq reserved reserved
      uint8_t n = PCD_ReadRegister(DivIrqReg);
    if (n & 0x04) {                 // CRCIRq bit set - calculation done
      PCD_WriteRegister(CommandReg, PCD_Idle);  // Stop calculating CRC for new content in the FIFO.
      // Transfer the result from the registers to the result buffer
      result[0] = PCD_ReadRegister(CRCResultRegL);
      result[1] = PCD_ReadRegister(CRCResultRegH);
      return STATUS_OK;
    }
    yield();
  }
  while ((uint32_t) (millis()) < deadline);

  // 89ms passed and nothing happened. Communication with the MFRC522 might be down.
  return STATUS_TIMEOUT;
} // End PCD_CalculateCRC()

void PCD_StopCrypto1() {
  // Clear MFCrypto1On bit
  PCD_ClearRegisterBitMask(Status2Reg, 0x08); // Status2Reg[7..0] bits are: TempSensClear I2CForceHS reserved reserved MFCrypto1On ModemState[2:0]
} // End PCD_StopCrypto1()
