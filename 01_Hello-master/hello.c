/*	simple Hello World, for cc65, for NES
 *  writing to the screen with rendering disabled
 *	using neslib
 *	Doug Fraker 2018
 */

#include "LIB/neslib.h"
#include "LIB/nesdoug.h"
#include <stdint.h>

#define BLACK 0x0f
#define DK_GY 0x00
#define LT_GY 0x10
#define WHITE 0x30
// there's some oddities in the palette code, black must be 0x0f, white must be 0x30

uint16_t frame_counter = 0;

uint8_t update_list[] = {
	// VRAM update header will be written here by write_vram_update_header()
	0, 0,
	// length of NT_UPD_HORZ data
	13,
	// data
	' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
	NT_UPD_EOF};

void write_vram_update_header(uint8_t *update_list, uint8_t x, uint8_t y)
{
	uint16_t address = NTADR_A(x, y);
	update_list[0] = NT_UPD_HORZ | (address >> 8);
	update_list[1] = address & 0xff;
}

const uint8_t palette[] = {
	BLACK, DK_GY, LT_GY, WHITE,
	0, 0, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0};

/// @brief Format a 16-bit unsigned integer as a decimal string. No leading zeros are added.
/// @param output
/// @param value
/// @return pointer to the end of the formatted string
char *format_u16(char *output, uint16_t value)
{
	uint16_t divisor = 10000;
	uint8_t leading_zero = 1;
	if (value == 0)
	{
		*output++ = '0';
		return output;
	}
	while (divisor > 0)
	{
		uint8_t digit = value / divisor;
		if (digit != 0 || !leading_zero)
		{
			*output++ = '0' + digit;
			leading_zero = 0;
		}
		value %= divisor;
		divisor /= 10;
	}
	return output;
}

void wait_for_vram_update(const uint8_t *update_list)
{
	ppu_wait_nmi();
	++frame_counter;
	set_vram_update(update_list);
}

void print_frame_counter(void)
{
	uint8_t i;
	write_vram_update_header(update_list, 0, 1);
	update_list[3] = 'F';
	update_list[4] = 'r';
	update_list[5] = 'a';
	update_list[6] = 'm';
	update_list[7] = 'e';
	update_list[8] = ':';
	update_list[9] = ' ';
	for (i = 10; i < 16; ++i)
	{
		update_list[i] = ' ';
	}
	format_u16((char *)&update_list[10], frame_counter);
	wait_for_vram_update(update_list);
}

void print_hello(void)
{
	write_vram_update_header(update_list, 0, 3);
	update_list[3] = 'H';
	update_list[4] = 'e';
	update_list[5] = 'l';
	update_list[6] = 'l';
	update_list[7] = 'o';
	update_list[8] = ' ';
	update_list[9] = 'R';
	update_list[10] = 'o';
	update_list[11] = 'x';
	update_list[12] = 'i';
	update_list[13] = '!';
	update_list[14] = ' ';
	update_list[15] = ' ';
	wait_for_vram_update(update_list);
}

void print_pad(uint8_t pad)
{
	write_vram_update_header(update_list, 0, 5);
	update_list[3] = 'P';
	update_list[4] = 'a';
	update_list[5] = 'd';
	update_list[6] = ':';
	update_list[7] = ' ';
	update_list[8] = (pad & PAD_UP) ? '^' : ' ';
	update_list[9] = (pad & PAD_DOWN) ? 'v' : ' ';
	update_list[10] = (pad & PAD_LEFT) ? '<' : ' ';
	update_list[11] = (pad & PAD_RIGHT) ? '>' : ' ';
	update_list[12] = (pad & PAD_A) ? 'A' : ' ';
	update_list[13] = (pad & PAD_B) ? 'B' : ' ';
	update_list[14] = (pad & PAD_SELECT) ? 'S' : ' ';
	update_list[15] = (pad & PAD_START) ? 'T' : ' ';
	wait_for_vram_update(update_list);
}

void main(void)
{
	ppu_off();
	pal_bg(palette);
	ppu_on_all();
	while (1)
	{
		const uint8_t pad = pad_poll(0);
		print_frame_counter();
		print_hello();
		print_pad(pad);
	}
}
