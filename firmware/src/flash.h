/*
 * flash.h - the REAL flash driver: programs the STM32's own flash while
 * the CPU runs from it. Exposed to the shared code as g_flash, the
 * sb_flash_t "HAL" (common/sb_flash.h).
 */
#ifndef FLASH_H
#define FLASH_H

#include "sb_flash.h"

extern const sb_flash_t g_flash;

#endif /* FLASH_H */
