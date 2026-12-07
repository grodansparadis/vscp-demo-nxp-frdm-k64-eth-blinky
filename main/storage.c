/*
  storage.c - Saved registers in the last 4 KB sector of the program flash

  The MK64FN1M0 has 1 MB program flash in 4 KB sectors; the code uses the
  first sectors and the registers are saved in the last one (0x000FF000).
  The data is stored with a magic number, its size and a checksum, so an
  empty or old sector is not used. Writes are delayed by the caller (one
  second after the last change). The header is written last: an interrupted
  save leaves no valid header and so is not used.

  This file is part of the VSCP (https://www.vscp.org)

  The MIT License (MIT)
  Copyright (C) 2026 Ake Hedman, the VSCP project <info@vscp.org>
*/

#include <stdio.h>
#include <string.h>

#include "fsl_flash.h"

#include "blinky.h"

#define STORAGE_ADDR   0x000ff000u // The last 4 KB sector
#define STORAGE_SECTOR 4096u
#define STORAGE_MAGIC  0x56534350u // "VSCP"
#define PROGRAM_ALIGN  8u          // FTFE: 8 byte phrases

typedef struct {
  uint32_t magic;
  uint16_t size;
  uint16_t checksum;
} storage_header_t;

static flash_config_t s_flash;
static bool s_ok;

static uint16_t
checksum(const uint8_t *p, size_t size)
{
  // This detects corrupted stored data; it is not a cryptographic checksum.
  uint16_t sum = 0x5555;
  for (size_t i = 0; i < size; i++) {
    sum = (uint16_t) ((sum << 1) | (sum >> 15)) ^ p[i];
  }
  return sum;
}

static bool
flash_init(void)
{
  if (!s_ok) {
    s_ok = (kStatus_Success == FLASH_Init(&s_flash));
    if (!s_ok) {
      printf("Flash: init failed, registers are not saved\n");
    }
  }
  return s_ok;
}

bool
storage_load(void *data, size_t size)
{
  const storage_header_t *header = (const storage_header_t *) STORAGE_ADDR;
  const uint8_t *stored          = (const uint8_t *) (STORAGE_ADDR + sizeof(storage_header_t));
  if ((size > STORAGE_SECTOR - sizeof(storage_header_t)) || (STORAGE_MAGIC != header->magic) ||
      (size != header->size) || (checksum(stored, size) != header->checksum)) {
    return false;
  }
  memcpy(data, stored, size);
  return true;
}

void
storage_save(const void *data, size_t size)
{
  // Data (padded to whole phrases), the header phrase is written last
  uint8_t buf[256 + PROGRAM_ALIGN];
  storage_header_t header = { STORAGE_MAGIC, (uint16_t) size, checksum(data, size) };
  // Flash is programmed in eight-byte phrases, so round the payload up.
  uint32_t padded         = (uint32_t) ((size + PROGRAM_ALIGN - 1) & ~(PROGRAM_ALIGN - 1));

  if ((size > sizeof(buf) - PROGRAM_ALIGN) || !flash_init()) {
    printf("Could not save the registers\n");
    return;
  }
  memset(buf, 0xff, sizeof(buf));
  memcpy(buf, data, size);

  // Keep interrupt handlers from executing while the program flash is busy.
  __disable_irq();
  status_t status = FLASH_Erase(&s_flash, STORAGE_ADDR, STORAGE_SECTOR, kFTFx_ApiEraseKey);
  if (kStatus_Success == status) {
    status = FLASH_Program(&s_flash, STORAGE_ADDR + sizeof(storage_header_t), buf, padded);
  }
  if (kStatus_Success == status) {
    status = FLASH_Program(&s_flash, STORAGE_ADDR, (uint8_t *) &header, sizeof(header));
  }
  __enable_irq();

  if (kStatus_Success != status) {
    printf("Could not save the registers (flash error %ld)\n", (long) status);
  }
}
