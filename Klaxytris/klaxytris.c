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
#define KL_FIELD_WIDTH 10
#define KL_FIELD_HEIGHT 16
#define KL_FIELD_SCREEN_POSITION_X 10
#define KL_FIELD_SCREEN_POSITION_Y 4
#define KL_AUTO_FALLING_INTERVAL 24
#define KL_MANUAL_MOVE_INTERVAL 8
#define KL_MAX_PIECE_WIDTH 4
#define KL_MAX_PIECE_HEIGHT 4

typedef struct
{
	uint8_t cells[KL_FIELD_WIDTH * KL_FIELD_HEIGHT];
} kl_field;

typedef bool kl_field_cell;

typedef struct
{
	kl_field_cell cells[KL_MAX_PIECE_WIDTH * KL_MAX_PIECE_HEIGHT];
} kl_shape;

typedef struct
{
	uint8_t x;
	uint8_t y;
	kl_shape shape;
} kl_falling_piece;

typedef struct
{
	bool is_game_over;
	kl_falling_piece falling_piece;
	kl_field field;
} kl_visible_state;

typedef uint8_t kl_timespan;

kl_visible_state game_state;
kl_visible_state game_state_snapshot_for_printing;
kl_timespan frame_counter = 0;
kl_timespan next_auto_fall_time = 0;
bool is_moving_manually = false;
kl_timespan next_manual_move_time = KL_MANUAL_MOVE_INTERVAL;
uint8_t previous_pad_state = 0;
bool has_seeded_rng = false;

uint8_t update_list[] = {
	// VRAM update header will be written here by write_vram_update_header()
	0, 0,
	// length of NT_UPD_HORZ data
	13,
	// data
	' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',
	NT_UPD_EOF};

static const kl_shape square_shape = {
	{1, 1, 0, 0,
	 1, 1, 0, 0,
	 0, 0, 0, 0,
	 0, 0, 0, 0}};

static const kl_shape line_shape = {
	{1, 0, 0, 0,
	 1, 0, 0, 0,
	 1, 0, 0, 0,
	 1, 0, 0, 0}};

static const kl_shape t_shape = {
	{0, 1, 0, 0,
	 1, 1, 1, 0,
	 0, 0, 0, 0,
	 0, 0, 0, 0}};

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

kl_field_cell read_field_cell(const kl_field *field, uint8_t x, uint8_t y)
{
	const uint16_t index = (y * KL_FIELD_WIDTH) + x;
	return field->cells[index];
}

void write_field_cell(kl_field *field, uint8_t x, uint8_t y, kl_field_cell value)
{
	const uint16_t index = (y * KL_FIELD_WIDTH) + x;
	field->cells[index] = value;
}

bool has_collision(const kl_field *field, const kl_falling_piece *piece)
{
	uint8_t x, y, field_x, field_y;
	for (y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		for (x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			if (piece->shape.cells[y * KL_MAX_PIECE_WIDTH + x])
			{
				field_x = piece->x + x;
				field_y = piece->y + y;
				if (field_x >= KL_FIELD_WIDTH || field_y >= KL_FIELD_HEIGHT)
				{
					return true;
				}
				if (read_field_cell(field, field_x, field_y))
				{
					return true;
				}
			}
		}
	}
	return false;
}

void pop_next_shape(kl_shape *shape)
{
	const uint8_t random = rand8();
	switch (random % 3)
	{
	case 0:
		*shape = square_shape;
		break;
	case 1:
		*shape = line_shape;
		break;
	case 2:
		*shape = t_shape;
		break;
	}
}

void spawn_piece(kl_visible_state *visible)
{
	const uint8_t x = KL_FIELD_WIDTH / 2;
	const uint8_t y = 0;
	kl_falling_piece new_piece;
	new_piece.x = x;
	new_piece.y = y;
	pop_next_shape(&new_piece.shape);
	if (has_collision(&game_state.field, &new_piece))
	{
		visible->is_game_over = true;
		return;
	}
	visible->falling_piece = new_piece;
}

void merge_piece_into_field(kl_field *field, const kl_falling_piece *piece)
{
	uint8_t x, y;
	for (y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		for (x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			if (piece->shape.cells[y * KL_MAX_PIECE_WIDTH + x])
			{
				write_field_cell(field, piece->x + x, piece->y + y, 1);
			}
		}
	}
}

bool try_move(kl_visible_state *visible, int8_t dx, int8_t dy)
{
	visible->falling_piece.x += dx;
	visible->falling_piece.y += dy;
	if (has_collision(&visible->field, &visible->falling_piece))
	{
		visible->falling_piece.x -= dx;
		visible->falling_piece.y -= dy;
		return false;
	}
	return true;
}

void fall_one_line(kl_visible_state *visible)
{
	if (try_move(visible, 0, 1))
	{
		return;
	}
	merge_piece_into_field(&visible->field, &visible->falling_piece);
	spawn_piece(visible);
}

void update_logic(kl_visible_state *visible, uint8_t pad)
{
	const kl_timespan delta = 1;
	next_auto_fall_time += delta;
	if (is_moving_manually)
	{
		next_manual_move_time += delta;
	}
	for (;;)
	{
		if (next_auto_fall_time >= KL_AUTO_FALLING_INTERVAL)
		{
			fall_one_line(visible);
			next_auto_fall_time -= KL_AUTO_FALLING_INTERVAL;
			continue;
		}
		if (pad & PAD_DOWN)
		{
			is_moving_manually = true;
			if (next_manual_move_time >= KL_MANUAL_MOVE_INTERVAL)
			{
				fall_one_line(visible);
				next_manual_move_time -= KL_MANUAL_MOVE_INTERVAL;
			}
		}
		else if (pad & PAD_LEFT)
		{
			is_moving_manually = true;
			if (next_manual_move_time >= KL_MANUAL_MOVE_INTERVAL)
			{
				try_move(visible, -1, 0);
				next_manual_move_time -= KL_MANUAL_MOVE_INTERVAL;
			}
		}
		else if (pad & PAD_RIGHT)
		{
			is_moving_manually = true;
			if (next_manual_move_time >= KL_MANUAL_MOVE_INTERVAL)
			{
				try_move(visible, 1, 0);
				next_manual_move_time -= KL_MANUAL_MOVE_INTERVAL;
			}
		}
		else
		{
			is_moving_manually = false;
			next_manual_move_time = KL_MANUAL_MOVE_INTERVAL;
		}
		break;
	}
}

void handle_input(void)
{
	const uint8_t pad = pad_poll(0);
	const uint8_t pad_new = get_pad_new(0);
	if (!has_seeded_rng && (pad != 0))
	{
		set_rand((frame_counter << 8) | pad);
		has_seeded_rng = true;
	}
	update_logic(&game_state, pad | pad_new);
}

void wait_for_vram_update(const uint8_t *update_list)
{
	ppu_wait_nmi();
	++frame_counter;
	set_vram_update(update_list);
	handle_input();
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

void print_game_over(void)
{
	uint8_t i;
	write_vram_update_header(update_list, KL_FIELD_SCREEN_POSITION_X, KL_FIELD_SCREEN_POSITION_Y);
	update_list[3] = 'G';
	update_list[4] = 'a';
	update_list[5] = 'm';
	update_list[6] = 'e';
	update_list[7] = ' ';
	update_list[8] = 'O';
	update_list[9] = 'v';
	update_list[10] = 'e';
	update_list[11] = 'r';
	for (i = 12; i < 16; ++i)
	{
		update_list[i] = ' ';
	}
	wait_for_vram_update(update_list);
}

void print_field(kl_visible_state *visible)
{
	uint8_t i, j;
	for (j = 0; j < KL_FIELD_HEIGHT; ++j)
	{
		write_vram_update_header(update_list, KL_FIELD_SCREEN_POSITION_X - 1, KL_FIELD_SCREEN_POSITION_Y + j + 1);
		update_list[3] = '|';
		for (i = 0; i < KL_FIELD_WIDTH; ++i)
		{
			bool has_block = false;
			if (i >= visible->falling_piece.x && i < visible->falling_piece.x + KL_MAX_PIECE_WIDTH &&
				j >= visible->falling_piece.y && j < visible->falling_piece.y + KL_MAX_PIECE_HEIGHT && visible->falling_piece.shape.cells[(j - visible->falling_piece.y) * KL_MAX_PIECE_WIDTH + (i - visible->falling_piece.x)])
			{
				has_block = true;
			}
			else if (read_field_cell(&visible->field, i, j))
			{
				has_block = true;
			}
			update_list[4 + i] = has_block ? KL_BLOCK_CHAR : ' ';
		}
		update_list[4 + KL_FIELD_WIDTH] = '|';
		for (i = 5 + KL_FIELD_WIDTH; i < 15; ++i)
		{
			update_list[i] = ' ';
		}
		wait_for_vram_update(update_list);
	}
}

void main(void)
{
	ppu_off();
	pal_bg(palette);
	ppu_on_all();
	spawn_piece(&game_state);
	while (1)
	{
		print_frame_counter();
		game_state_snapshot_for_printing = game_state;
		if (game_state.is_game_over)
		{
			print_game_over();
		}
		print_field(&game_state_snapshot_for_printing);
		print_field_borders();
	}
}
