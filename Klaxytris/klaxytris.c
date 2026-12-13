/*	simple Hello World, for cc65, for NES
 *  writing to the screen with rendering disabled
 *	using neslib
 *	Doug Fraker 2018
 */

#include "LIB/neslib.h"
#include "LIB/nesdoug.h"
#include <stdint.h>
#include <stdbool.h>

#define BLACK 0x0f
#define DK_GY 0x00
#define LT_GY 0x10
#define WHITE 0x30
// there's some oddities in the palette code, black must be 0x0f, white must be 0x30

#define KL_BLOCK_CHAR '#'
#define KL_FIELD_WIDTH 4
#define KL_FIELD_HEIGHT 20
#define KL_FIELD_SCREEN_POSITION_X 10
#define KL_FIELD_SCREEN_POSITION_Y 4
#define KL_AUTO_FALLING_INTERVAL 40

typedef struct
{
	uint8_t groups[(KL_FIELD_WIDTH * KL_FIELD_HEIGHT) / 8];
} kl_field;

kl_field field;

typedef bool kl_field_cell;

typedef struct
{
	uint8_t x;
	uint8_t y;
} kl_falling_piece;

kl_falling_piece falling_piece;

typedef uint8_t kl_timespan;

kl_timespan frame_counter = 0;
kl_timespan last_logic_update_time = 0;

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

void print_pad(uint8_t pad)
{
	write_vram_update_header(update_list, 16, 1);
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

kl_field_cell read_field_cell(uint8_t x, uint8_t y)
{
	const uint16_t group_index = ((y * KL_FIELD_WIDTH) + x) / 8;
	return (field.groups[group_index] >> (x % 8)) & 1;
}

void write_field_cell(uint8_t x, uint8_t y, kl_field_cell value)
{
	const uint16_t group_index = ((y * KL_FIELD_WIDTH) + x) / 8;
	if (value)
	{
		field.groups[group_index] |= (1 << (x % 8));
	}
	else
	{
		field.groups[group_index] &= ~(1 << (x % 8));
	}
}

void print_field_border(uint8_t y)
{
	uint8_t i;
	write_vram_update_header(update_list, KL_FIELD_SCREEN_POSITION_X - 1, y);
	for (i = 0; i < (KL_FIELD_WIDTH + 2); ++i)
	{
		update_list[3 + i] = '-';
	}
	for (i = (5 + KL_FIELD_WIDTH); i < 16; ++i)
	{
		update_list[i] = ' ';
	}
	wait_for_vram_update(update_list);
}

void print_field_borders(void)
{
	print_field_border(KL_FIELD_SCREEN_POSITION_Y + KL_FIELD_HEIGHT + 1);
}

void print_field(void)
{
	uint8_t i, j;
	for (j = 0; j < KL_FIELD_HEIGHT; ++j)
	{
		write_vram_update_header(update_list, KL_FIELD_SCREEN_POSITION_X - 1, KL_FIELD_SCREEN_POSITION_Y + j + 1);
		update_list[3] = '|';
		for (i = 0; i < KL_FIELD_WIDTH; ++i)
		{
			update_list[4 + i] = ((i == falling_piece.x && j == falling_piece.y) || read_field_cell(i, j)) ? KL_BLOCK_CHAR : ' ';
		}
		update_list[4 + KL_FIELD_WIDTH] = '|';
		for (i = 5 + KL_FIELD_WIDTH; i < 15; ++i)
		{
			update_list[i] = ' ';
		}
		wait_for_vram_update(update_list);
	}
}

void spawn_piece(void)
{
	falling_piece.y = 0;
	falling_piece.x = KL_FIELD_WIDTH / 2;
}

void fall_one_line(void)
{
	if (falling_piece.y < (KL_FIELD_HEIGHT - 1))
	{
		if (!read_field_cell(falling_piece.x, falling_piece.y + 1))
		{
			falling_piece.y++;
			return;
		}
	}
	write_field_cell(falling_piece.x, falling_piece.y, 1);
	spawn_piece();
}

void update_logic(uint8_t pad)
{
	// handle overflow
	kl_timespan delta = (frame_counter < last_logic_update_time) ? (0xFF - last_logic_update_time + frame_counter + 1) : (frame_counter - last_logic_update_time);
	while (delta >= KL_AUTO_FALLING_INTERVAL)
	{
		fall_one_line();
		delta -= KL_AUTO_FALLING_INTERVAL;
		last_logic_update_time += KL_AUTO_FALLING_INTERVAL;
	}
	if (pad & PAD_DOWN)
	{
		fall_one_line();
	}
	if (pad & PAD_LEFT)
	{
		if (falling_piece.x > 0)
		{
			falling_piece.x--;
		}
	}
	if (pad & PAD_RIGHT)
	{
		if (falling_piece.x < (KL_FIELD_WIDTH - 1))
		{
			falling_piece.x++;
		}
	}
}

void main(void)
{
	ppu_off();
	pal_bg(palette);
	ppu_on_all();
	spawn_piece();
	while (1)
	{
		const uint8_t pad = pad_poll(0);
		update_logic(pad);
		print_frame_counter();
		print_pad(pad);
		print_field();
		print_field_borders();
	}
}
