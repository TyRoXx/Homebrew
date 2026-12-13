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

#pragma bss - name(push, "ZEROPAGE")

// GLOBAL VARIABLES
// all variables should be global for speed
// zeropage global is even faster

uint16_t frame_counter = 0;

uint8_t update_list[] = {
	// VRAM update header will be written here by write_vram_update_header()
	0, 0,
	// length of NT_UPD_HORZ data
	12,
	// data
	'F', 'r', 'a', 'm', 'e', ':', ' ', ' ', ' ', ' ', ' ', ' ',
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

void main(void)
{
	ppu_off();
	pal_bg(palette);
	ppu_on_all();

	while (1)
	{
		uint8_t i;
		ppu_wait_nmi(); // wait one frame
		write_vram_update_header(update_list, 0, 1);
		++frame_counter;
		for (i = 10; i < 15; ++i)
		{
			update_list[i] = ' ';
		}
		format_u16((char *)&update_list[10], frame_counter);
		set_vram_update(update_list);
	}
}
