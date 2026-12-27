#pragma once
#include <stdint.h>
#include <stddef.h>
#define FLASH_PAGE_SIZE 256u
#define FLASH_SECTOR_SIZE 4096u
#define SRAM_BASE 0x20000000u
#define SRAM_END 0x20042000u
#define XIP_BASE 0x10000000u
extern uint8_t mock_flash[];
#define XIP_NOCACHE_NOALLOC_BASE mock_flash
void flash_range_erase(uint32_t at,size_t n);
void flash_range_program(uint32_t at,const uint8_t *p,size_t n);
