#include "PICC.h"
#include "PCD.h"
#include "usart.h"
#include <stddef.h>



void PICC_DumpToSerial(Uid *uid  //< Pointer to Uid struct returned from a successful PICC_Select().
                ) {
  MIFARE_Key key;

  // Dump UID, SAK and Type
  PICC_DumpDetailsToSerial(uid);

  // Dump contents
  enum PICC_Type piccType = PICC_GetType(uid->sak);
  switch (piccType) {
    case PICC_TYPE_MIFARE_MINI:
    case PICC_TYPE_MIFARE_1K:
    case PICC_TYPE_MIFARE_4K:
      // All keys are set to FFFFFFFFFFFFh at chip delivery from the factory.
      for (uint8_t i = 0; i < 6; i++) {
        key.keyByte[i] = 0xFF;
      }
      PICC_DumpMifareClassicToSerial(uid, piccType, &key);
      break;

    case PICC_TYPE_MIFARE_UL:
      PICC_DumpMifareUltralightToSerial();
      break;

    case PICC_TYPE_ISO_14443_4:
    case PICC_TYPE_MIFARE_DESFIRE:
    case PICC_TYPE_ISO_18092:
    case PICC_TYPE_MIFARE_PLUS:
    case PICC_TYPE_TNP3XXX:
      USART_printString("Dumping memory contents not implemented for that PICC type.");
      USART_newLine();
      break;

    case PICC_TYPE_UNKNOWN:
    case PICC_TYPE_NOT_COMPLETE:
    default:
      break; // No memory dump here
  }

  USART_newLine();
  PICC_HaltA(); // Already done if it was a MIFARE Classic PICC.
} // End PICC_DumpToSerial()

void PICC_DumpDetailsToSerial(Uid *uid ///< Pointer to Uid struct returned from a successful PICC_Select().
                  ) {
  // UID
  USART_printString("Card UID:");
  for (uint8_t i = 0; i < uid->size; i++) {
    if(uid->uidByte[i] < 0x10)
      USART_printString(" 0");
    else
      USART_printString(" ");
    USART_printHex(uid->uidByte[i], HEX);
  }
  USART_newLine();

  // SAK
  USART_printString("Card SAK: ");
  if(uid->sak < 0x10)
    USART_printString("0");
  USART_printHex(uid->sak, HEX);

  // (suggested) PICC type
  enum PICC_Type piccType = PICC_GetType(uid->sak);
  USART_printString("PICC type: ");
  USART_printInt((uint32_t)PICC_GetTypeName(piccType));
} // End PICC_DumpDetailsToSerial()


enum PICC_Type PICC_GetType(uint8_t sak   ///< The SAK byte returned from PICC_Select().
                    ) {
  // http://www.nxp.com/documents/application_note/AN10833.pdf
  // 3.2 Coding of Select Acknowledge (SAK)
  // ignore 8-bit (iso14443 starts with LSBit = bit 1)
  // fixes wrong type for manufacturer Infineon (http://nfc-tools.org/index.php?title=ISO14443A)
  sak &= 0x7F;
  switch (sak) {
    case 0x04:  return PICC_TYPE_NOT_COMPLETE;  // UID not complete
    case 0x09:  return PICC_TYPE_MIFARE_MINI;
    case 0x08:  return PICC_TYPE_MIFARE_1K;
    case 0x18:  return PICC_TYPE_MIFARE_4K;
    case 0x00:  return PICC_TYPE_MIFARE_UL;
    case 0x10:
    case 0x11:  return PICC_TYPE_MIFARE_PLUS;
    case 0x01:  return PICC_TYPE_TNP3XXX;
    case 0x20:  return PICC_TYPE_ISO_14443_4;
    case 0x40:  return PICC_TYPE_ISO_18092;
    default:  return PICC_TYPE_UNKNOWN;
  }
} // End PICC_GetType()


enum StatusCode PICC_HaltA() {
  enum StatusCode result;
  uint8_t buffer[4];

  // Build command buffer
  buffer[0] = PICC_CMD_HLTA;
  buffer[1] = 0;
  // Calculate CRC_A
  result = PCD_CalculateCRC(buffer, 2, &buffer[2]);
  if (result != STATUS_OK) {
    return result;
  }

  // Send the command.
  // The standard says:
  //    If the PICC responds with any modulation during a period of 1 ms after the end of the frame containing the
  //    HLTA command, this response shall be interpreted as 'not acknowledge'.
  // We interpret that this way: Only STATUS_TIMEOUT is a success.


  result = PCD_TransceiveData(buffer, sizeof(buffer), NULL , 0,  NULL, 0, true);
  if (result == STATUS_TIMEOUT) {
    return STATUS_OK;
  }
  if (result == STATUS_OK) { // That is ironically NOT ok in this case ;-)
    return STATUS_ERROR;
  }
  return result;
} // End PICC_HaltA()


void PICC_DumpMifareClassicToSerial( Uid *uid,     ///< Pointer to Uid struct returned from a successful PICC_Select().
                        enum PICC_Type piccType, ///< One of the PICC_Type enums.
                        MIFARE_Key *key   ///< Key A used for all sectors.
                      ) {
  uint8_t no_of_sectors = 0;
  switch (piccType) {
    case PICC_TYPE_MIFARE_MINI:
      // Has 5 sectors * 4 blocks/sector * 16 bytes/block = 320 bytes.
      no_of_sectors = 5;
      break;

    case PICC_TYPE_MIFARE_1K:
      // Has 16 sectors * 4 blocks/sector * 16 bytes/block = 1024 bytes.
      no_of_sectors = 16;
      break;

    case PICC_TYPE_MIFARE_4K:
      // Has (32 sectors * 4 blocks/sector + 8 sectors * 16 blocks/sector) * 16 bytes/block = 4096 bytes.
      no_of_sectors = 40;
      break;

    default: // Should not happen. Ignore.
      break;
  }

  // Dump sectors, highest address first.
  if (no_of_sectors) {
    USART_printString("Sector Block   0  1  2  3   4  5  6  7   8  9 10 11  12 13 14 15  AccessBits");
    USART_newLine();
    for (int8_t i = no_of_sectors - 1; i >= 0; i--) {
      PICC_DumpMifareClassicSectorToSerial(uid, key, i);
    }
  }
  PICC_HaltA(); // Halt the PICC before stopping the encrypted session.
  PCD_StopCrypto1();
} // End PICC_DumpMifareClassicToSerial()


void PICC_DumpMifareClassicSectorToSerial(Uid *uid,      ///< Pointer to Uid struct returned from a successful PICC_Select().
                          MIFARE_Key *key,  ///< Key A for the sector.
                          uint8_t sector     ///< The sector to dump, 0..39.
                          ) {
  enum StatusCode status;
  uint8_t firstBlock;    // Address of lowest address to dump actually last block dumped)
  uint8_t no_of_blocks;    // Number of blocks in sector
  bool isSectorTrailer; // Set to true while handling the "last" (ie highest address) in the sector.

  // The access bits are stored in a peculiar fashion.
  // There are four groups:
  //    g[3]  Access bits for the sector trailer, block 3 (for sectors 0-31) or block 15 (for sectors 32-39)
  //    g[2]  Access bits for block 2 (for sectors 0-31) or blocks 10-14 (for sectors 32-39)
  //    g[1]  Access bits for block 1 (for sectors 0-31) or blocks 5-9 (for sectors 32-39)
  //    g[0]  Access bits for block 0 (for sectors 0-31) or blocks 0-4 (for sectors 32-39)
  // Each group has access bits [C1 C2 C3]. In this code C1 is MSB and C3 is LSB.
  // The four CX bits are stored together in a nible cx and an inverted nible cx_.
  uint8_t c1, c2, c3;    // Nibbles
  uint8_t c1_, c2_, c3_;   // Inverted nibbles
  bool invertedError;   // True if one of the inverted nibbles did not match
  uint8_t g[4];        // Access bits for each of the four groups.
  uint8_t group;       // 0-3 - active group for access bits
  bool firstInGroup;    // True for the first block dumped in the group

  // Determine position and size of sector.
  if (sector < 32) { // Sectors 0..31 has 4 blocks each
    no_of_blocks = 4;
    firstBlock = sector * no_of_blocks;
  }
  else if (sector < 40) { // Sectors 32-39 has 16 blocks each
    no_of_blocks = 16;
    firstBlock = 128 + (sector - 32) * no_of_blocks;
  }
  else { // Illegal input, no MIFARE Classic PICC has more than 40 sectors.
    return;
  }

  // Dump blocks, highest address first.
  uint8_t byteCount;
  uint8_t buffer[18];
  uint8_t blockAddr;
  isSectorTrailer = true;
  invertedError = false;  // Avoid "unused variable" warning.
  for (int8_t blockOffset = no_of_blocks - 1; blockOffset >= 0; blockOffset--) {
    blockAddr = firstBlock + blockOffset;
    // Sector number - only on first line
    if (isSectorTrailer) {
      if(sector < 10)
        USART_printString("   "); // Pad with spaces
      else
        USART_printString("  "); // Pad with spaces
      USART_printInt(sector);
      USART_printString("  "); // Pad with spaces
    }
    else {
        USART_printString("       ");
    }
    // Block number
    if(blockAddr < 10)
      USART_printString("  "); // Pad with spaces
    else {
      if(blockAddr < 100)
        USART_printString("  "); // Pad with spaces
      else
        USART_printString("  "); // Pad with spaces
    }
    USART_printInt(blockAddr);
    USART_printString("  ");
    // Establish encrypted communications before reading the first block
    if (isSectorTrailer) {
      status = PCD_Authenticate(PICC_CMD_MF_AUTH_KEY_A, firstBlock, key, uid);
      if (status != STATUS_OK) {
          USART_printString("PCD_Authenticate() failed: ");
          USART_printString(GetStatusCodeName(status));
          USART_newLine();
        return;
      }
    }
    // Read block
    byteCount = sizeof(buffer);
    status = MIFARE_Read(blockAddr, buffer, &byteCount);
    if (status != STATUS_OK) {
        USART_printString("MIFARE_Read() failed: ");
        USART_printString(GetStatusCodeName(status));
        USART_newLine();
      continue;
    }
    // Dump data
    for (uint8_t index = 0; index < 16; index++) {
      if(buffer[index] < 0x10)
        USART_printString(" 0");
      else
        USART_printString(" ");
      USART_printHex(buffer[index], HEX);
      if ((index % 4) == 3) {
        USART_printString(" ");
      }
    }
    // Parse sector trailer data
    if (isSectorTrailer) {
      c1  = buffer[7] >> 4;
      c2  = buffer[8] & 0xF;
      c3  = buffer[8] >> 4;
      c1_ = buffer[6] & 0xF;
      c2_ = buffer[6] >> 4;
      c3_ = buffer[7] & 0xF;
      invertedError = (c1 != (~c1_ & 0xF)) || (c2 != (~c2_ & 0xF)) || (c3 != (~c3_ & 0xF));
      g[0] = ((c1 & 1) << 2) | ((c2 & 1) << 1) | ((c3 & 1) << 0);
      g[1] = ((c1 & 2) << 1) | ((c2 & 2) << 0) | ((c3 & 2) >> 1);
      g[2] = ((c1 & 4) << 0) | ((c2 & 4) >> 1) | ((c3 & 4) >> 2);
      g[3] = ((c1 & 8) >> 1) | ((c2 & 8) >> 2) | ((c3 & 8) >> 3);
      isSectorTrailer = false;
    }

    // Which access group is this block in?
    if (no_of_blocks == 4) {
      group = blockOffset;
      firstInGroup = true;
    }
    else {
      group = blockOffset / 5;
      firstInGroup = (group == 3) || (group != (blockOffset + 1) / 5);
    }

    if (firstInGroup) {
      // Print access bits
      USART_printString(" [ ");
      USART_printInt((g[group] >> 2) & 1);
      USART_printString(" ");
      USART_printInt((g[group] >> 1) & 1);
      USART_printString(" ");
      USART_printInt((g[group] >> 0) & 1);
      USART_printString(" ] ");
      if (invertedError) {
          USART_printString(" Inverted access bits did not match! ");
      }
    }

    if (group != 3 && (g[group] == 1 || g[group] == 6)) { // Not a sector trailer, a value block
      int32_t value = ((int32_t)buffer[3]<<24) | ((int32_t)buffer[2]<<16) | ((int32_t)buffer[1]<<8) | (int32_t)(buffer[0]);
      USART_printString(" Value=0x");
      USART_printHex(value, HEX);
      USART_printString(" Adr=0x");
      USART_printHex(buffer[12], HEX);
    }
    USART_newLine();
  }

  return;
} // End PICC_DumpMifareClassicSectorToSerial()

enum StatusCode PCD_Authenticate(uint8_t command,   ///< PICC_CMD_MF_AUTH_KEY_A or PICC_CMD_MF_AUTH_KEY_B
                      uint8_t blockAddr,   ///< The block number. See numbering in the comments in the .h file.
                      MIFARE_Key *key,  ///< Pointer to the Crypteo1 key to use (6 bytes)
                      Uid *uid      ///< Pointer to Uid struct. The first 4 bytes of the UID is used.
                      ) {
  uint8_t waitIRq = 0x10;    // IdleIRq

  // Build command buffer
  uint8_t sendData[12];
  sendData[0] = command;
  sendData[1] = blockAddr;
  for (uint8_t i = 0; i < MF_KEY_SIZE; i++) {  // 6 key bytes
    sendData[2+i] = key->keyByte[i];
  }
  // Use the last uid bytes as specified in http://cache.nxp.com/documents/application_note/AN10927.pdf
  // section 3.2.5 "MIFARE Classic Authentication".
  // The only missed case is the MF1Sxxxx shortcut activation,
  // but it requires cascade tag (CT) byte, that is not part of uid.
  for (uint8_t i = 0; i < 4; i++) {        // The last 4 bytes of the UID
    sendData[8+i] = uid->uidByte[i+uid->size-4];
  }

  // Start the authentication.
  return PCD_CommunicateWithPICC(PCD_MFAuthent, waitIRq, &sendData[0], sizeof(sendData), NULL, 0,  0, 0, false);
} // End PCD_Authenticate()


char* GetStatusCodeName(enum StatusCode code  ///< One of the StatusCode enums.
                    ) {
  switch (code) {
    case STATUS_OK:       return ("Success.");
    case STATUS_ERROR:      return ("Error in communication.");
    case STATUS_COLLISION:    return ("Collision detected.");
    case STATUS_TIMEOUT:    return ("Timeout in communication.");
    case STATUS_NO_ROOM:    return ("A buffer is not big enough.");
    case STATUS_INTERNAL_ERROR: return ("Internal error in the code. Should not happen.");
    case STATUS_INVALID:    return ("Invalid argument.");
    case STATUS_CRC_WRONG:    return ("The CRC_A does not match.");
    case STATUS_MIFARE_NACK:  return ("A MIFARE PICC responded with NAK.");
    default:          return ("Unknown error");
  }
} // End GetStatusCodeName()

char* PICC_GetTypeName(enum PICC_Type piccType ///< One of the PICC_Type enums.
                          ) {
  switch (piccType) {
    case PICC_TYPE_ISO_14443_4:   return ("PICC compliant with ISO/IEC 14443-4");
    case PICC_TYPE_ISO_18092:   return ("PICC compliant with ISO/IEC 18092 (NFC)");
    case PICC_TYPE_MIFARE_MINI:   return ("MIFARE Mini, 320 bytes");
    case PICC_TYPE_MIFARE_1K:   return ("MIFARE 1KB");
    case PICC_TYPE_MIFARE_4K:   return ("MIFARE 4KB");
    case PICC_TYPE_MIFARE_UL:   return ("MIFARE Ultralight or Ultralight C");
    case PICC_TYPE_MIFARE_PLUS:   return ("MIFARE Plus");
    case PICC_TYPE_MIFARE_DESFIRE:  return ("MIFARE DESFire");
    case PICC_TYPE_TNP3XXX:     return ("MIFARE TNP3XXX");
    case PICC_TYPE_NOT_COMPLETE:  return ("SAK indicates UID is not complete.");
    case PICC_TYPE_UNKNOWN:
    default:            return ("Unknown type");
  }
} // End PICC_GetTypeName()

enum StatusCode MIFARE_Read( uint8_t blockAddr,   ///< MIFARE Classic: The block (0-0xff) number. MIFARE Ultralight: The first page to return data from.
                             uint8_t *buffer,   ///< The buffer to store the data in
                             uint8_t *bufferSize  ///< Buffer size, at least 18 bytes. Also number of bytes returned if STATUS_OK.
                    ) {
  enum StatusCode result;

  // Sanity check
  if (buffer == NULL || *bufferSize < 18) {
    return STATUS_NO_ROOM;
  }

  // Build command buffer
  buffer[0] = PICC_CMD_MF_READ;
  buffer[1] = blockAddr;
  // Calculate CRC_A
  result = PCD_CalculateCRC(buffer, 2, &buffer[2]);
  if (result != STATUS_OK) {
    return result;
  }

  // Transmit the buffer and receive the response, validate CRC_A.
  return PCD_TransceiveData(buffer, 4, buffer, bufferSize, NULL, 0, true);
} // End MIFARE_Read()

void PICC_DumpMifareUltralightToSerial() {
  enum StatusCode status;
  uint8_t byteCount;
  uint8_t buffer[18];
  uint8_t i;

  USART_printString("Page  0  1  2  3");
  // Try the mpages of the original Ultralight. Ultralight C has more pages.
  for (uint8_t page = 0; page < 16; page +=4) { // Read returns data for 4 pages at a time.
    // Read pages
    byteCount = sizeof(buffer);
    status = MIFARE_Read(page, buffer, &byteCount);
    if (status != STATUS_OK) {
      USART_printString("MIFARE_Read() failed: ");
      USART_printString(GetStatusCodeName(status));
      USART_newLine();
      break;
    }
    // Dump data
    for (uint8_t offset = 0; offset < 4; offset++) {
      i = page + offset;
      if(i < 10)
        USART_printString("  "); // Pad with spaces
      else
        USART_printString(" "); // Pad with spaces
      USART_printInt(i);
      USART_printString("  ");
      for (uint8_t index = 0; index < 4; index++) {
        i = 4 * offset + index;
        if(buffer[i] < 0x10)
          USART_printString(" 0");
        else
          USART_printString(" ");
        USART_printHex(buffer[i], HEX);
      }
      USART_newLine();
    }
  }
} // End PICC_DumpMifareUltralightToSerial()
