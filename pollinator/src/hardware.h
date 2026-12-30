#ifndef POLLINATOR_HARDWARE_H
#define POLLINATOR_HARDWARE_H

#include <stdint.h>

#ifndef __CC65__
#define __fastcall__
#endif

#define BLOCK_SIZE 512u
#define SRAM_BASE UINT32_C(0x080000)
#define SRAM_BATCH_SIZE UINT32_C(0x020000)

extern uint32_t memory_position;
extern unsigned int block_length;
extern unsigned char io_buffer[BLOCK_SIZE];
extern uint32_t transfer_crc;

int __fastcall__ uart_read(unsigned char timeout);
unsigned char __fastcall__ uart_write(unsigned char byte);
void uart_guard_delay(void);
void timer_start(void);
void timer_update(void);
void timer_show(void);
unsigned char __fastcall__ uart_receive(unsigned char store);
void copy_from_sram(void);
void __fastcall__ update_transfer_crc(const unsigned char *bytes);
uint16_t __fastcall__ sector_crc(const unsigned char *bytes);

void __fastcall__ spi_control(unsigned char flags);
int __fastcall__ spi_exchange(unsigned char byte);

void display_init(void);
void display_clear(void);
void __fastcall__ display_put(unsigned char character);
void display_newline(void);
unsigned int display_line_position(void);
void __fastcall__ display_seek(unsigned int position);

#endif
