// Language: C23
#include <ines.h>
#include <neslib.h>
#include <nesdoug.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

MAPPER_PRG_ROM_KB(32);
MAPPER_PRG_NVRAM_KB(8);
MAPPER_CHR_ROM_KB(8);
MAPPER_USE_BATTERY;
MAPPER_USE_VERTICAL_MIRRORING;

extern const unsigned char TestMusic3_music_data[];

#define COLOR_DK_GY 0x00
#define COLOR_BLUE 0x02
#define COLOR_RED 0x05
#define COLOR_BLACK 0x0f
#define COLOR_LT_GY 0x10
#define COLOR_WHITE 0x30
// there's some oddities in the palette code, black must be 0x0f, white must be 0x30

#define KL_TILE_BLOCK_DESIGN_0 0x80
#define KL_TILE_BORDER_VERTICAL_RIGHT 0x81
#define KL_TILE_BORDER_VERTICAL_LEFT 0x85
#define KL_TILE_BORDER_HORIZONTAL_BOTTOM 0x82
#define KL_TILE_CORNER_BOTTOM_RIGHT 0x83
#define KL_TILE_CORNER_BOTTOM_LEFT 0x84
#define KL_TILE_CORNER_TOP_LEFT 0x86
#define KL_TILE_CORNER_TOP_RIGHT 0x87
#define KL_TILE_BORDER_HORIZONTAL_TOP 0x88
#define KL_TILE_BLOCK_DESIGN_1 0x89
#define KL_TILE_BLOCK_DESIGN_2 0x8A
#define KL_TILE_FIELD_BACKGROUND 0x8B
#define KL_NAMETABLE_ATTRIBUTE_TABLE_OFFSET 0x03C0
#define KL_NAMETABLE_ATTRIBUTE_TABLE_WIDTH 8
#define KL_FIELD_WIDTH 10
#define KL_FIELD_INVISIBLE_ROWS 4
#define KL_FIELD_HEIGHT (23 + KL_FIELD_INVISIBLE_ROWS)
#define KL_FIELD_SCREEN_POSITION_X 10
#define KL_FIELD_SCREEN_POSITION_Y 4
#define KL_INITIAL_MANUAL_MOVE_INTERVAL 6
#define KL_FASTER_MANUAL_MOVE_INTERVAL 4
#define KL_MAX_PIECE_WIDTH 4
#define KL_MAX_PIECE_HEIGHT 4
#define KL_SCORE_PER_LINE 10
#define KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE 13
// Reserve the rest of NTSC vblank for OAM DMA, a palette update, and NMI overhead.
#define KL_VRAM_UPDATE_CYCLE_BUDGET 1100
// Upper bounds for a sequential update, including possible page crossings.
#define KL_VRAM_UPDATE_BASE_CYCLES 80
#define KL_VRAM_UPDATE_BYTE_CYCLES 17
#define KL_MESSAGE_POSITION_X 10
#define KL_MESSAGE_POSITION_Y 2
#define KL_HIGH_SCORE_POSITION_X 10
#define KL_HIGH_SCORE_POSITION_Y 5
#define KL_NEXT_PIECE_SCREEN_POSITION_X 25
#define KL_NEXT_PIECE_SCREEN_POSITION_Y 7
#define KL_STATISTICS_SCREEN_POSITION_X 1
#define KL_STATISTICS_SCREEN_POSITION_Y 6
#define KL_LEVEL_SCREEN_POSITION_X 21
#define KL_LEVEL_SCREEN_POSITION_Y 1
#define KL_LINES_CLEARED_SCREEN_POSITION_X 21
#define KL_LINES_CLEARED_SCREEN_POSITION_Y 2
#define KL_SETTINGS_SCREEN_POSITION_X 10
#define KL_SETTINGS_SCREEN_POSITION_Y 9
#define KL_MAX_LEVEL 255
#define KL_INITIAL_PIECES_PER_LEVEL 15
enum : uint8_t
{
	KL_SHAPE_SQUARE,
	KL_SHAPE_LINE,
	KL_SHAPE_T,
	KL_SHAPE_L,
	KL_SHAPE_J,
	KL_SHAPE_S,
	KL_SHAPE_Z,
	KL_SHAPE_CIRCLE,
	KL_SHAPE_HALF_I,
	KL_SHAPE_BIG_T,
	KL_SHAPE_PLANE,
	KL_SHAPE_SQUARE_3,
	KL_SHAPE_TRIANGLE,
	KL_SHAPE_DOTS,
	KL_SHAPE_COUNT
};
#define KL_ACTIVE_SHAPE_SUBSET_SIZE 7
#define KL_SHAPE_BAG_EVEN_SECTION (KL_ACTIVE_SHAPE_SUBSET_SIZE * 3)
#define KL_SHAPE_BAG_SIZE (KL_SHAPE_BAG_EVEN_SECTION + 4)
#define KL_SETTING_RNG_COUNT 3
#define KL_SCREEN_WIDTH_IN_TILES 32
#define KL_SCREEN_HEIGHT_IN_TILES 30
#define KL_MAX_START_LEVEL 29
#define KL_ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

#ifdef KL_DEBUG
static volatile uint16_t kl_failure_line;

__attribute__((noinline, noreturn)) static void kl_debug_fail(uint16_t line);

// Assertion conditions must not have side effects: they are omitted in release builds.
#define KL_UNREACHABLE() kl_debug_fail(__LINE__)
#define KL_ASSERT(condition)         \
	do                               \
	{                                \
		if (!(condition))            \
			kl_debug_fail(__LINE__); \
	} while (0)
#else
#define KL_UNREACHABLE() __builtin_unreachable()
#define KL_ASSERT(condition) ((void)0)
#endif
typedef bool kl_neutral_field_cell;

#define KL_DESIGNED_FIELD_CELL_EMPTY 0
#define KL_DESIGNED_FIELD_CELL_0 1
#define KL_DESIGNED_FIELD_CELL_1 2
#define KL_DESIGNED_FIELD_CELL_2 3

typedef uint8_t kl_designed_field_cell;

typedef struct
{
	// kl_designed_field_cells, bit packed (2 bits each)
	uint8_t cells[(KL_FIELD_WIDTH + 3) / 4];
	// make sizeof(kl_field_row) a power of two for faster accesses to rows in kl_field
	uint8_t alignment_padding;
} kl_field_row;

static_assert(
	(sizeof(kl_field_row) & (sizeof(kl_field_row) - 1)) == 0,
	"kl_field_row size must be a power of two");

typedef struct
{
	kl_field_row rows[KL_FIELD_HEIGHT];
} kl_field;

typedef struct
{
	kl_neutral_field_cell cells[KL_MAX_PIECE_WIDTH];
} kl_piece_row;

typedef struct
{
	kl_piece_row rows[KL_MAX_PIECE_HEIGHT];
} kl_shape;

typedef struct
{
	uint8_t x;
	uint8_t y;
	kl_shape shape;
	// must not be EMPTY
	kl_designed_field_cell design;
} kl_falling_piece;

typedef enum : uint8_t
{
	KL_SCREEN_START,
	KL_SCREEN_GAME
} kl_screen;

typedef uint8_t kl_shape_type;

typedef struct
{
	kl_shape_type types[KL_ACTIVE_SHAPE_SUBSET_SIZE];
} kl_active_shape_subset;

typedef struct
{
	uint8_t value;
} kl_active_shape_index;

typedef struct
{
	uint16_t pieces_spawned[KL_SHAPE_COUNT];
} kl_statistics;

typedef struct
{
	bool is_game_over;
	kl_falling_piece falling_piece;
	kl_field field;
	uint16_t score;
	kl_active_shape_index next_piece;
	uint8_t level;
	kl_statistics statistics;
	uint16_t lines_cleared;
} kl_visible_state;

typedef uint16_t kl_timespan;

typedef enum : uint8_t
{
	KL_MESSAGE_NONE,
	KL_MESSAGE_START,
	KL_MESSAGE_GAME_OVER,
	KL_MESSAGE_PAUSED
} kl_message;

typedef struct
{
	kl_active_shape_index next_shapes[KL_SHAPE_BAG_SIZE];
	uint8_t next_shape_index;
} kl_shape_bag;

typedef struct
{
	uint16_t score;
	uint8_t level;
} kl_highscore_entry;

typedef enum : uint8_t
{
	KL_SETTING_RNG_RANDOM,
	KL_SETTING_RNG_FAIR,
	KL_SETTING_RNG_BAD,
	KL_NUMBER_OF_RNG_SETTINGS
} kl_setting_rng;

typedef enum : uint8_t
{
	KL_PALETTE_TEXT,
	KL_PALETTE_BLOCKS
} kl_palette;

typedef struct
{
	uint8_t color_2;
	uint8_t color_3;
} kl_block_color_scheme;

typedef enum : uint8_t
{
	KL_MENU_POINT_RNG,
	KL_MENU_POINT_START_LEVEL,
	KL_MENU_POINT_SPEED,
	KL_MENU_POINT_SHAPES,
	KL_NUMBER_OF_MENU_POINTS
} kl_menu_point;

typedef enum : uint8_t
{
	KL_SPEED_SETTING_NORMAL,
	KL_SPEED_SETTING_FAST,
	KL_SPEED_SETTING_CONSTANT,
	KL_NUMBER_OF_SPEED_SETTINGS
} kl_speed_setting;

typedef enum : uint8_t
{
	KL_SHAPES_SETTING_CLASSIC,
	KL_SHAPES_SETTING_CRAZY,
	KL_NUMBER_OF_SHAPES_SETTINGS
} kl_shapes_setting;

typedef struct
{
	kl_setting_rng rng;
	uint8_t start_level;
	kl_speed_setting speed;
	kl_shapes_setting shapes;
} kl_settings;

typedef struct
{
	bool has_printed_high_score;
	bool has_printed_rng_setting;
	kl_settings settings;
	kl_settings last_printed_settings;
	kl_menu_point current_menu_point;
	kl_menu_point last_printed_point_highlight;
	bool was_up_pressed;
	bool was_down_pressed;
	bool was_left_pressed;
	bool was_right_pressed;
} kl_start_screen_state;

typedef struct
{
	kl_shape_bag shape_bag;
	kl_timespan next_auto_fall_time;
	bool is_paused;
	bool is_moving_manually;
	uint8_t push_down_distance;
	kl_timespan next_manual_move_time;
	uint8_t current_manual_move_duration;
	bool is_rotate_left_button_down;
	bool is_rotate_right_button_down;
	kl_visible_state visible_state;
	uint16_t pieces_placed_on_current_level;
	kl_settings settings;
	bool is_first_paint;
} kl_game_logic_state;

typedef struct
{
	bool has_printed_fixed_elements;
	kl_visible_state visible_state_snapshot_for_printing;
	kl_field field_including_falling_piece;
	kl_shape piece_printing;
	kl_designed_field_cell piece_printing_design;
	uint8_t piece_printing_tile;
	uint16_t last_score_printed;
	uint8_t last_level_printed;
	uint16_t last_lines_cleared_printed;
	kl_falling_piece last_falling_piece_on_screen;
	kl_field last_field_on_screen;
	kl_active_shape_index last_next_piece_on_screen;
	kl_statistics last_statistics_on_screen;
	kl_block_color_scheme last_configured_block_colors;
} kl_game_rendering_state;

typedef struct
{
	kl_game_logic_state logic;
	kl_game_rendering_state rendering;
} kl_game_screen_state;

typedef union
{
	kl_start_screen_state start_screen;
	kl_game_screen_state game_screen;
} kl_screen_state_union;

typedef struct
{
	kl_screen_state_union screen_state;
	kl_screen current_screen;
	bool is_start_pressed;
	bool is_select_pressed;
	kl_screen last_configured_bg_palette;
	kl_message last_message_printed;
	kl_timespan frame_counter;
	bool has_seeded_rng;
	uint32_t rng_state;
	uint8_t update_list[100];
	uint8_t update_list_used;
	uint16_t update_list_cycles;
} kl_globals;

static kl_globals globals;

typedef struct
{
	uint16_t version;
	uint16_t high_score;
	uint8_t level;
} kl_saved_game;

static volatile kl_saved_game saved_game __attribute__((section(".prg_ram")));

static kl_active_shape_index make_active_shape_index(uint8_t value)
{
	KL_ASSERT(value < KL_ACTIVE_SHAPE_SUBSET_SIZE);
	kl_active_shape_index index;
	index.value = value;
	return index;
}

static const kl_shape square_shape = {
	{{{1, 1, 0, 0}},
	 {{1, 1, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape line_shape = {
	{{{1, 1, 1, 1}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape t_shape = {
	{{{0, 1, 0, 0}},
	 {{1, 1, 1, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape j_shape = {
	{{{1, 0, 0, 0}},
	 {{1, 1, 1, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape l_shape = {
	{{{0, 0, 1, 0}},
	 {{1, 1, 1, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape s_shape = {
	{{{0, 1, 1, 0}},
	 {{1, 1, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape z_shape = {
	{{{1, 1, 0, 0}},
	 {{0, 1, 1, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape circle_shape = {
	{{{0, 1, 0, 0}},
	 {{1, 0, 1, 0}},
	 {{0, 1, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape half_i_shape = {
	{{{1, 1, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape big_t_shape = {
	{{{1, 1, 1, 0}},
	 {{0, 1, 0, 0}},
	 {{0, 1, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape plane_shape = {
	{{{1, 0, 1, 0}},
	 {{0, 1, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape square_3_shape = {
	{{{1, 1, 1, 0}},
	 {{1, 1, 1, 0}},
	 {{1, 1, 1, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape triangle_shape = {
	{{{1, 1, 0, 0}},
	 {{1, 0, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_shape dots_shape = {
	{{{1, 0, 1, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}},
	 {{0, 0, 0, 0}}}};

static const kl_active_shape_subset *get_active_shape_subset(kl_shapes_setting setting)
{
	static const kl_active_shape_subset classic_shapes = {{KL_SHAPE_SQUARE, KL_SHAPE_LINE, KL_SHAPE_T, KL_SHAPE_L, KL_SHAPE_J, KL_SHAPE_S, KL_SHAPE_Z}};
	static const kl_active_shape_subset crazy_shapes = {{KL_SHAPE_CIRCLE, KL_SHAPE_HALF_I, KL_SHAPE_BIG_T, KL_SHAPE_PLANE, KL_SHAPE_SQUARE_3, KL_SHAPE_TRIANGLE, KL_SHAPE_DOTS}};
	switch (setting)
	{
	case KL_SHAPES_SETTING_CLASSIC:
		return &classic_shapes;
	case KL_SHAPES_SETTING_CRAZY:
		return &crazy_shapes;
	default:
		KL_UNREACHABLE();
	}
}

static void get_shape_dimensions(const kl_shape *shape, uint8_t *first_non_empty_row, uint8_t *first_non_empty_column, uint8_t *width, uint8_t *height)
{
	uint8_t min_x = KL_MAX_PIECE_WIDTH;
	uint8_t max_x = 0;
	uint8_t min_y = KL_MAX_PIECE_HEIGHT;
	uint8_t max_y = 0;
	*first_non_empty_row = KL_MAX_PIECE_HEIGHT;
	*first_non_empty_column = KL_MAX_PIECE_WIDTH;
	*width = 0;
	*height = 0;
	for (uint8_t y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		for (uint8_t x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			if (shape->rows[y].cells[x])
			{
				if (x < min_x)
				{
					min_x = x;
				}
				if (x > max_x)
				{
					max_x = x;
				}
				if (y < min_y)
				{
					min_y = y;
				}
				if (y > max_y)
				{
					max_y = y;
				}
			}
		}
	}
	KL_ASSERT(min_x < KL_MAX_PIECE_WIDTH);
	KL_ASSERT(min_y < KL_MAX_PIECE_HEIGHT);
	*width = max_x - min_x + 1;
	*height = max_y - min_y + 1;
	*first_non_empty_row = min_y;
	*first_non_empty_column = min_x;
}

static void rotate_shape(const kl_shape *src, kl_shape *rotated, const bool rotate_left)
{
	uint8_t actual_width = 0, actual_height = 0;
	uint8_t relevant_size;
	uint8_t first_non_empty_row = 0;
	uint8_t first_non_empty_column = 0;
	uint8_t min_x = KL_MAX_PIECE_WIDTH;
	uint8_t min_y = KL_MAX_PIECE_HEIGHT;

	memset(rotated->rows, 0, sizeof(rotated->rows));
	get_shape_dimensions(src, &first_non_empty_row, &first_non_empty_column, &actual_width, &actual_height);
	relevant_size = actual_width > actual_height ? actual_width : actual_height;
	for (uint8_t y = 0; y < actual_height; ++y)
	{
		for (uint8_t x = 0; x < actual_width; ++x)
		{
			if (src->rows[first_non_empty_row + y].cells[first_non_empty_column + x])
			{
				const uint8_t target_x = rotate_left ? y : relevant_size - 1 - y;
				const uint8_t target_y = rotate_left ? relevant_size - 1 - x : x;
				if (target_x < min_x)
				{
					min_x = target_x;
				}
				if (target_y < min_y)
				{
					min_y = target_y;
				}
			}
		}
	}
	for (uint8_t y = 0; y < actual_height; ++y)
	{
		for (uint8_t x = 0; x < actual_width; ++x)
		{
			if (src->rows[first_non_empty_row + y].cells[first_non_empty_column + x])
			{
				const uint8_t target_x = rotate_left ? y : relevant_size - 1 - y;
				const uint8_t target_y = rotate_left ? relevant_size - 1 - x : x;
				rotated->rows[target_y - min_y].cells[target_x - min_x] = true;
			}
		}
	}
}

static int8_t get_rotation_center_offset(const uint8_t old_dimension, const uint8_t new_dimension)
{
	const int8_t difference = (int8_t)old_dimension - (int8_t)new_dimension;
	// Round half-cell offsets away from zero so reverse rotations cancel.
	if (difference > 0)
	{
		return (difference + 1) / 2;
	}
	if (difference < 0)
	{
		return (difference - 1) / 2;
	}
	return 0;
}

static bool is_row_equal(const kl_field_row *row1, const kl_field_row *row2)
{
	for (uint8_t i = 0; i < (sizeof(row1->cells) / sizeof(row1->cells[0])); ++i)
	{
		if (row1->cells[i] != row2->cells[i])
		{
			return false;
		}
	}
	return true;
}

static void load_high_score(kl_highscore_entry *loaded)
{
	switch (saved_game.version)
	{
	case 0:
		loaded->score = saved_game.high_score;
		// unknown
		loaded->level = 0;
		return;
	case 1:
		loaded->score = saved_game.high_score;
		loaded->level = saved_game.level;
		return;
	default:
		loaded->score = 0;
		loaded->level = 0;
		return;
	}
}

static void save_high_score(const uint16_t high_score, const uint8_t level)
{
	saved_game.version = 1;
	saved_game.high_score = high_score;
	saved_game.level = level;
}

static void seed_rng_from_frame_counter(void)
{
	globals.rng_state = 0x9e3779b9UL ^ globals.frame_counter;
}

static uint8_t next_random_u8(void)
{
	// AI generated Xorshift RNG as a replacement for the terrible rand8() function
	uint32_t value = globals.rng_state;
	value ^= value << 13;
	value ^= value >> 17;
	value ^= value << 5;
	globals.rng_state = value;
	value *= 0x9e3779bbUL;
	return (uint8_t)(value >> 24);
}

static uint8_t get_random_u8(const uint8_t max)
{
	// use rejection sampling to avoid modulo bias
	const uint16_t range = (uint16_t)max + 1;
	const uint16_t limit = 256 - (256 % range);
	for (;;)
	{
		const uint8_t value = next_random_u8();
		if (value < limit)
		{
			return (uint8_t)(value % range);
		}
	}
}

static bool is_update_list_full(void)
{
	const uint8_t max_update_size = 3 + KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE + 1;
	const uint16_t max_update_cycles = KL_VRAM_UPDATE_BASE_CYCLES + KL_VRAM_UPDATE_BYTE_CYCLES * KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE;
	return (globals.update_list_used + max_update_size + 1) > sizeof(globals.update_list) ||
		   (globals.update_list_cycles + max_update_cycles) > KL_VRAM_UPDATE_CYCLE_BUDGET;
}

static uint8_t *allocate_vram_update_1_byte_payload(void)
{
	KL_ASSERT(globals.update_list_used + 3 + 1 <= sizeof(globals.update_list));
	KL_ASSERT(globals.update_list_cycles + KL_VRAM_UPDATE_BASE_CYCLES + KL_VRAM_UPDATE_BYTE_CYCLES <= KL_VRAM_UPDATE_CYCLE_BUDGET);
	uint8_t *update = globals.update_list + globals.update_list_used;
	globals.update_list_used += 3;
	globals.update_list_cycles += KL_VRAM_UPDATE_BASE_CYCLES + KL_VRAM_UPDATE_BYTE_CYCLES;
	update[3] = NT_UPD_EOF;
	return update;
}

static uint8_t *allocate_vram_update_dynamic_payload(const uint8_t payload_size)
{
	KL_ASSERT(payload_size > 0 && payload_size <= KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE);
	KL_ASSERT(globals.update_list_used + 3 + payload_size + 1 <= sizeof(globals.update_list));
	KL_ASSERT(globals.update_list_cycles + KL_VRAM_UPDATE_BASE_CYCLES + KL_VRAM_UPDATE_BYTE_CYCLES * payload_size <= KL_VRAM_UPDATE_CYCLE_BUDGET);
	uint8_t *update = globals.update_list + globals.update_list_used;
	globals.update_list_used += 3 + payload_size;
	globals.update_list_cycles += KL_VRAM_UPDATE_BASE_CYCLES + KL_VRAM_UPDATE_BYTE_CYCLES * payload_size;
	update[2] = payload_size;
	update[3 + payload_size] = NT_UPD_EOF;
	return update;
}

static uint8_t *write_vram_update_header_horizontally(const uint8_t payload_size, const uint8_t x, const uint8_t y)
{
	if (payload_size == 1)
	{
		uint8_t *update = allocate_vram_update_1_byte_payload();
		const uint16_t address = NTADR_A(x, y);
		update[0] = (address >> 8);
		update[1] = address & 0xff;
		return &update[2];
	}
	uint8_t *update = allocate_vram_update_dynamic_payload(payload_size);
	const uint16_t address = NTADR_A(x, y);
	update[0] = NT_UPD_HORZ | (address >> 8);
	update[1] = address & 0xff;
	return &update[3];
}

static uint8_t *write_vram_update_header_vertically(const uint8_t payload_size, const uint8_t x, const uint8_t y)
{
	const uint16_t address = NTADR_A(x, y);
	uint8_t *update = allocate_vram_update_dynamic_payload(payload_size);
	update[0] = NT_UPD_VERT | (address >> 8);
	update[1] = address & 0xff;
	return &update[3];
}

static uint8_t palette[] = {
	COLOR_BLACK, COLOR_DK_GY, COLOR_LT_GY, COLOR_WHITE,
	COLOR_BLACK, COLOR_WHITE, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0};

/// @brief Format a 16-bit unsigned integer as a decimal string. No leading zeros are added.
/// @param output
/// @param value
/// @return pointer to the end of the formatted string
static char *format_u16(char *output, const uint16_t value)
{
	uint16_t divisor = 10000;
	uint16_t remaining = value;
	uint8_t leading_zero = 1;
	if (remaining == 0)
	{
		*output++ = '0';
		return output;
	}
	while (divisor > 0)
	{
		const uint8_t digit = remaining / divisor;
		if (digit != 0 || !leading_zero)
		{
			*output++ = '0' + digit;
			leading_zero = 0;
		}
		remaining %= divisor;
		divisor /= 10;
	}
	return output;
}

#ifdef KL_DEBUG
__attribute__((noinline, noreturn)) static void kl_debug_fail(const uint16_t line)
{
	volatile uint8_t *const ppu_ctrl = (volatile uint8_t *)0x2000;
	volatile uint8_t *const ppu_mask = (volatile uint8_t *)0x2001;
	volatile uint8_t *const ppu_status = (volatile uint8_t *)0x2002;
	volatile uint8_t *const ppu_scroll = (volatile uint8_t *)0x2005;
	char line_number[5];

	kl_failure_line = line;
	// Stop NMI updates before writing directly to VRAM, even if the update list is invalid.
	*ppu_ctrl = 0;
	*ppu_mask = 0;
	(void)*ppu_status;
	vram_adr(NAMETABLE_A);
	vram_fill(' ', 960);
	vram_fill(0, 64);
	vram_adr(0x3f00);
	vram_put(COLOR_BLACK);
	vram_put(COLOR_WHITE);
	vram_put(COLOR_WHITE);
	vram_put(COLOR_WHITE);
	vram_adr(NTADR_A(8, 11));
	vram_write("ASSERTION FAILED", 16);
	vram_adr(NTADR_A(10, 14));
	vram_write("LINE: ", 6);
	char *line_number_end = format_u16(line_number, line);
	vram_write(line_number, line_number_end - line_number);
	vram_adr(NTADR_A(8, 17));
	vram_write("RESET TO RESTART", 16);
	(void)*ppu_status;
	*ppu_scroll = 0;
	*ppu_scroll = 0;
	*ppu_mask = 0x0a;
	for (;;)
	{
	}
}
#endif

static kl_designed_field_cell read_row_cell(const kl_field_row *row, const uint8_t x)
{
	KL_ASSERT(x < KL_FIELD_WIDTH);
	return (row->cells[x / 4] >> ((x % 4) * 2)) & 0x03;
}

static void write_row_cell(kl_field_row *row, const uint8_t x, const kl_designed_field_cell value)
{
	const uint8_t cell_index = x / 4;
	const uint8_t bit_offset = (x % 4) * 2;
	KL_ASSERT(x < KL_FIELD_WIDTH);
	KL_ASSERT(value <= KL_DESIGNED_FIELD_CELL_2);
	row->cells[cell_index] = (row->cells[cell_index] & ~(0x03 << bit_offset)) | (value << bit_offset);
}

static kl_designed_field_cell read_field_cell(const kl_field *field, const uint8_t x, const uint8_t y)
{
	KL_ASSERT(y < KL_FIELD_HEIGHT);
	return read_row_cell(&field->rows[y], x);
}

static void write_field_cell(kl_field *field, const uint8_t x, const uint8_t y, const kl_designed_field_cell value)
{
	KL_ASSERT(y < KL_FIELD_HEIGHT);
	write_row_cell(&field->rows[y], x, value);
}

static uint8_t get_tile_for_block_design(const kl_designed_field_cell design)
{
	switch (design)
	{
	case KL_DESIGNED_FIELD_CELL_EMPTY:
		return KL_TILE_FIELD_BACKGROUND;
	case KL_DESIGNED_FIELD_CELL_0:
		return KL_TILE_BLOCK_DESIGN_0;
	case KL_DESIGNED_FIELD_CELL_1:
		return KL_TILE_BLOCK_DESIGN_1;
	case KL_DESIGNED_FIELD_CELL_2:
		return KL_TILE_BLOCK_DESIGN_2;
	default:
		KL_UNREACHABLE();
	}
}

static bool has_collision(const kl_field *field, const kl_falling_piece *piece)
{
	KL_ASSERT(piece->design != KL_DESIGNED_FIELD_CELL_EMPTY);
	for (uint8_t y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		for (uint8_t x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			if (piece->shape.rows[y].cells[x])
			{
				const uint8_t field_x = piece->x + x;
				const uint8_t field_y = piece->y + y;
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

static bool is_row_empty(const kl_shape *shape, const uint8_t y)
{
	for (uint8_t x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
	{
		if (shape->rows[y].cells[x])
		{
			return false;
		}
	}
	return true;
}

static void shape_bag_init(kl_shape_bag *bag)
{
	bag->next_shape_index = KL_SHAPE_BAG_SIZE;
}

static kl_active_shape_index choose_a_least_picked_shape(const kl_statistics *statistics)
{
	uint16_t min_picked = statistics->pieces_spawned[0];
	uint8_t least_picked_shapes[KL_ACTIVE_SHAPE_SUBSET_SIZE];
	uint8_t count = 0;
	for (uint8_t i = 1; i < KL_ACTIVE_SHAPE_SUBSET_SIZE; ++i)
	{
		if (statistics->pieces_spawned[i] < min_picked)
		{
			min_picked = statistics->pieces_spawned[i];
		}
	}
	for (uint8_t i = 0; i < KL_ACTIVE_SHAPE_SUBSET_SIZE; ++i)
	{
		if (statistics->pieces_spawned[i] == min_picked)
		{
			least_picked_shapes[count++] = i;
		}
	}
	KL_ASSERT(count > 0);
	kl_active_shape_index result;
	result.value = least_picked_shapes[get_random_u8(count - 1)];
	return result;
}

static kl_active_shape_index peek_next_piece(kl_shape_bag *bag, const kl_statistics *statistics)
{
	KL_ASSERT(bag->next_shape_index <= KL_SHAPE_BAG_SIZE);
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	switch (globals.screen_state.game_screen.logic.settings.rng)
	{
	case KL_SETTING_RNG_RANDOM:
		if (bag->next_shape_index >= 1)
		{
			bag->next_shapes[0].value = get_random_u8(KL_ACTIVE_SHAPE_SUBSET_SIZE - 1);
			bag->next_shape_index = 0;
		}
		break;

	case KL_SETTING_RNG_FAIR:
		if (bag->next_shape_index == KL_SHAPE_BAG_SIZE)
		{
			bag->next_shape_index = 0;
			for (uint8_t i = 0; i < KL_SHAPE_BAG_EVEN_SECTION; ++i)
			{
				bag->next_shapes[i].value = (i % KL_ACTIVE_SHAPE_SUBSET_SIZE);
			}
			// add some unpredictable shapes
			for (uint8_t i = KL_SHAPE_BAG_EVEN_SECTION; i < (KL_SHAPE_BAG_SIZE - 1); ++i)
			{
				bag->next_shapes[i].value = get_random_u8(KL_ACTIVE_SHAPE_SUBSET_SIZE - 1);
			}
			// try to lower variance a little bit
			bag->next_shapes[KL_SHAPE_BAG_SIZE - 1] = choose_a_least_picked_shape(statistics);
			// shuffle the array
			for (uint8_t i = KL_SHAPE_BAG_SIZE - 1; i > 0; --i)
			{
				uint8_t j = get_random_u8(i);
				const kl_active_shape_index temp = bag->next_shapes[i];
				bag->next_shapes[i] = bag->next_shapes[j];
				bag->next_shapes[j] = temp;
			}
		}
		break;

	case KL_SETTING_RNG_BAD:
		if (bag->next_shape_index == KL_SHAPE_BAG_SIZE)
		{
			const uint8_t max = KL_SHAPE_BAG_SIZE - 1;
			const uint8_t random = get_random_u8(max);
			// most of the time the shape repeats, but not always
			const uint8_t min_series = 1;
			// make longer series less likely so that it won't be too boring
			const uint8_t series = min_series + (random * random / max);
			const uint8_t shape = get_random_u8(KL_ACTIVE_SHAPE_SUBSET_SIZE - 1);
			bag->next_shape_index = KL_SHAPE_BAG_SIZE - series;
			for (uint8_t i = bag->next_shape_index; i < KL_SHAPE_BAG_SIZE; ++i)
			{
				bag->next_shapes[i].value = shape;
			}
		}
		break;
	default:
		KL_UNREACHABLE();
	}
	KL_ASSERT(bag->next_shape_index < KL_SHAPE_BAG_SIZE);
	KL_ASSERT(bag->next_shapes[bag->next_shape_index].value < KL_ACTIVE_SHAPE_SUBSET_SIZE);
	return bag->next_shapes[bag->next_shape_index];
}

static void pop_next_piece(kl_shape_bag *bag)
{
	KL_ASSERT(bag->next_shape_index < KL_SHAPE_BAG_SIZE);
	bag->next_shape_index++;
}

static void select_next_piece(kl_visible_state *visible)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	visible->next_piece = peek_next_piece(&globals.screen_state.game_screen.logic.shape_bag, &visible->statistics);
	pop_next_piece(&globals.screen_state.game_screen.logic.shape_bag);
}

static void create_shape(kl_shape *shape, kl_designed_field_cell *design, const kl_shape_type type)
{
	KL_ASSERT(type < KL_SHAPE_COUNT);
	switch (type)
	{
	case KL_SHAPE_SQUARE:
		*shape = square_shape;
		*design = KL_DESIGNED_FIELD_CELL_0;
		break;
	case KL_SHAPE_LINE:
		*shape = line_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_T:
		*shape = t_shape;
		*design = KL_DESIGNED_FIELD_CELL_2;
		break;
	case KL_SHAPE_L:
		*shape = l_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_J:
		*shape = j_shape;
		*design = KL_DESIGNED_FIELD_CELL_0;
		break;
	case KL_SHAPE_S:
		*shape = s_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_Z:
		*shape = z_shape;
		*design = KL_DESIGNED_FIELD_CELL_2;
		break;
	case KL_SHAPE_CIRCLE:
		*shape = circle_shape;
		*design = KL_DESIGNED_FIELD_CELL_0;
		break;
	case KL_SHAPE_HALF_I:
		*shape = half_i_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_BIG_T:
		*shape = big_t_shape;
		*design = KL_DESIGNED_FIELD_CELL_2;
		break;
	case KL_SHAPE_PLANE:
		*shape = plane_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_SQUARE_3:
		*shape = square_3_shape;
		*design = KL_DESIGNED_FIELD_CELL_0;
		break;
	case KL_SHAPE_TRIANGLE:
		*shape = triangle_shape;
		*design = KL_DESIGNED_FIELD_CELL_1;
		break;
	case KL_SHAPE_DOTS:
		*shape = dots_shape;
		*design = KL_DESIGNED_FIELD_CELL_2;
		break;
	default:
		KL_UNREACHABLE();
	}
}

static void spawn_piece(kl_visible_state *visible, const kl_active_shape_subset *const active_shapes)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	uint8_t first_non_empty_row;
	uint8_t first_non_empty_column;
	uint8_t width, height;
	kl_falling_piece new_piece;
	KL_ASSERT(visible->next_piece.value < KL_ARRAY_SIZE(visible->statistics.pieces_spawned));
	visible->statistics.pieces_spawned[visible->next_piece.value]++;
	const kl_shape_type shape_type = active_shapes->types[visible->next_piece.value];
	create_shape(&new_piece.shape, &new_piece.design, shape_type);
	KL_ASSERT(new_piece.design != KL_DESIGNED_FIELD_CELL_EMPTY);
	get_shape_dimensions(&new_piece.shape, &first_non_empty_row, &first_non_empty_column, &width, &height);
	new_piece.x = (KL_FIELD_WIDTH / 2) - (width / 2) - first_non_empty_column;
	select_next_piece(visible);
	int8_t y;
	for (y = KL_FIELD_INVISIBLE_ROWS; y >= 0; --y)
	{
		new_piece.y = y - first_non_empty_row;
		if (!has_collision(&visible->field, &new_piece))
		{
			break;
		}
	}
	if (y < 0)
	{
		visible->is_game_over = true;
		kl_highscore_entry highscore;
		load_high_score(&highscore);
		if ((visible->score > highscore.score) || (visible->score == highscore.score && visible->level < highscore.level))
		{
			save_high_score(visible->score, visible->level);
		}
		return;
	}
	visible->falling_piece = new_piece;
}

static void merge_piece_into_field(kl_field *field, const kl_falling_piece *piece)
{
	KL_ASSERT(piece->design != KL_DESIGNED_FIELD_CELL_EMPTY);
	for (uint8_t y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		for (uint8_t x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			if (piece->shape.rows[y].cells[x])
			{
				KL_ASSERT(piece->x + x < KL_FIELD_WIDTH);
				KL_ASSERT(piece->y + y < KL_FIELD_HEIGHT);
				write_field_cell(field, piece->x + x, piece->y + y, piece->design);
			}
		}
	}
}

static bool try_move(kl_visible_state *visible, const int8_t dx, const int8_t dy)
{
	if (visible->is_game_over)
	{
		return false;
	}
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

static void rotate_piece(kl_visible_state *visible, const bool rotate_left)
{
	static const int8_t kick_offsets[][2] = {
		{0, 0},
		{-1, 0},
		{1, 0},
		{-2, 0},
		{2, 0},
		{0, -1},
		{0, 1},
		{-1, -1},
		{1, -1},
		{-1, 1},
		{1, 1},
		{0, -2},
		{0, 2},
		{-1, -2},
		{1, -2},
		{-1, 2},
		{1, 2}};
	kl_shape rotated;
	kl_falling_piece test_piece;
	uint8_t first_non_empty_row, first_non_empty_column;
	uint8_t old_width, old_height, new_width, new_height;
	test_piece = visible->falling_piece;
	get_shape_dimensions(&visible->falling_piece.shape, &first_non_empty_row, &first_non_empty_column, &old_width, &old_height);
	rotate_shape(&visible->falling_piece.shape, &rotated, rotate_left);
	get_shape_dimensions(&rotated, &first_non_empty_row, &first_non_empty_column, &new_width, &new_height);
	const int8_t rotation_dx = get_rotation_center_offset(old_width, new_width);
	const int8_t rotation_dy = get_rotation_center_offset(old_height, new_height);
	test_piece.shape = rotated;

	for (uint8_t kick_index = 0; kick_index < sizeof(kick_offsets) / sizeof(kick_offsets[0]); ++kick_index)
	{
		const int16_t test_x = (int16_t)visible->falling_piece.x + rotation_dx + kick_offsets[kick_index][0];
		const int16_t test_y = (int16_t)visible->falling_piece.y + rotation_dy + kick_offsets[kick_index][1];
		if (test_x < 0 || test_y < 0 ||
			test_x >= KL_FIELD_WIDTH || test_y >= KL_FIELD_HEIGHT)
		{
			continue;
		}

		test_piece.x = (uint8_t)test_x;
		test_piece.y = (uint8_t)test_y;
		if (!has_collision(&visible->field, &test_piece))
		{
			visible->falling_piece = test_piece;
			return;
		}
	}
}

static void check_completed_lines(kl_visible_state *visible)
{
	uint8_t completed_lines = 0;
	for (uint8_t y = 0; y < KL_FIELD_HEIGHT; ++y)
	{
		bool line_complete = true;
		for (uint8_t x = 0; x < KL_FIELD_WIDTH; ++x)
		{
			if (!read_field_cell(&visible->field, x, y))
			{
				line_complete = false;
				break;
			}
		}
		if (line_complete)
		{
			completed_lines++;
			for (uint8_t yy = y; yy > 0; --yy)
			{
				for (uint8_t x = 0; x < KL_FIELD_WIDTH; ++x)
				{
					write_field_cell(&visible->field, x, yy, read_field_cell(&visible->field, x, yy - 1));
				}
			}
			for (uint8_t x = 0; x < KL_FIELD_WIDTH; ++x)
			{
				write_field_cell(&visible->field, x, 0, 0);
			}
		}
	}
	KL_ASSERT(completed_lines <= KL_FIELD_HEIGHT);
	visible->score += KL_SCORE_PER_LINE * completed_lines * completed_lines;
	visible->lines_cleared += completed_lines;
}

static uint16_t calculate_push_down_score(const uint8_t push_down_distance)
{
	return push_down_distance / 4;
}

static bool fall_one_line(kl_visible_state *visible, const kl_active_shape_subset *const active_shapes)
{
	KL_ASSERT(visible->level <= KL_MAX_LEVEL);
	if (try_move(visible, 0, 1))
	{
		return true;
	}
	kl_game_screen_state *game_screen = &globals.screen_state.game_screen;
	merge_piece_into_field(&visible->field, &visible->falling_piece);
	visible->score += calculate_push_down_score(game_screen->logic.push_down_distance);
	game_screen->logic.push_down_distance = 0;
	check_completed_lines(visible);
	spawn_piece(visible, active_shapes);
	game_screen->logic.pieces_placed_on_current_level++;
	// slow down level advance so that the game won't become too fast too quickly
	if (game_screen->logic.pieces_placed_on_current_level >= (KL_INITIAL_PIECES_PER_LEVEL + visible->level * 2))
	{
		game_screen->logic.pieces_placed_on_current_level = 0;
		if (visible->level < KL_MAX_LEVEL)
		{
			visible->level++;
		}
	}
	return false;
}

static kl_timespan calculate_auto_fall_interval(const uint8_t level)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	KL_ASSERT(globals.screen_state.game_screen.logic.settings.speed < KL_NUMBER_OF_SPEED_SETTINGS);
	kl_timespan base_interval;
	kl_timespan min_interval;
	switch (globals.screen_state.game_screen.logic.settings.speed)
	{
	case KL_SPEED_SETTING_NORMAL:
		base_interval = 22;
		min_interval = 8;
		break;
	case KL_SPEED_SETTING_FAST:
		base_interval = 18;
		min_interval = 6;
		break;
	case KL_SPEED_SETTING_CONSTANT:
		base_interval = 22;
		min_interval = base_interval;
		break;
	default:
		KL_UNREACHABLE();
	}
	const kl_timespan speedup = level;
	const kl_timespan max_speedup = base_interval - min_interval;
	const kl_timespan interval = base_interval - (speedup > max_speedup ? max_speedup : speedup);
	return interval;
}

static void toggle_settings(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	KL_ASSERT(globals.screen_state.start_screen.settings.rng < KL_SETTING_RNG_COUNT);
	globals.screen_state.start_screen.settings.rng = (globals.screen_state.start_screen.settings.rng + 1) % KL_SETTING_RNG_COUNT;
}

static void check_game_reset(const uint8_t pad)
{
	if (globals.is_start_pressed || (pad & PAD_A))
	{
		if (!globals.has_seeded_rng)
		{
			seed_rng_from_frame_counter();
			globals.has_seeded_rng = true;
		}
		kl_settings settings;
		switch (globals.current_screen)
		{
		case KL_SCREEN_START:
			settings = globals.screen_state.start_screen.settings;
			break;
		case KL_SCREEN_GAME:
			settings = globals.screen_state.game_screen.logic.settings;
			break;
		}
		globals.current_screen = KL_SCREEN_GAME;
		kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
		memset(&game_screen->logic, 0, sizeof(game_screen->logic));
		// remember the settings
		game_screen->logic.settings = settings;
		// We keep the state of the field on screen so that the rendering can continue to display it correctly even after resetting the logic.
		memset(&game_screen->rendering.last_statistics_on_screen, 0xff, sizeof(game_screen->rendering.last_statistics_on_screen));
		game_screen->logic.visible_state.score = 0;
		game_screen->logic.visible_state.level = game_screen->logic.settings.start_level;
		game_screen->logic.visible_state.lines_cleared = 0;
		game_screen->logic.visible_state.is_game_over = false;
		memset(&game_screen->logic.visible_state.statistics, 0, sizeof(game_screen->logic.visible_state.statistics));
		game_screen->logic.pieces_placed_on_current_level = 0;
		game_screen->rendering.last_score_printed = 0xffff;
		game_screen->rendering.last_level_printed = 0xff;
		game_screen->rendering.last_lines_cleared_printed = 0xffff;
		game_screen->logic.next_manual_move_time = KL_INITIAL_MANUAL_MOVE_INTERVAL;
		game_screen->logic.is_paused = false;
		game_screen->logic.is_first_paint = true;
		shape_bag_init(&game_screen->logic.shape_bag);
		memset(game_screen->logic.visible_state.field.rows, 0, sizeof(game_screen->logic.visible_state.field.rows));
		select_next_piece(&game_screen->logic.visible_state);
		spawn_piece(&game_screen->logic.visible_state, get_active_shape_subset(game_screen->logic.settings.shapes));
	}
}

static void change_setting(const bool is_increasing)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	kl_start_screen_state *const start_screen = &globals.screen_state.start_screen;
	switch (start_screen->current_menu_point)
	{
	case KL_MENU_POINT_RNG:
		if (is_increasing)
		{
			start_screen->settings.rng++;
			if (start_screen->settings.rng >= KL_NUMBER_OF_RNG_SETTINGS)
			{
				start_screen->settings.rng = 0;
			}
		}
		else
		{
			if (start_screen->settings.rng == 0)
			{
				start_screen->settings.rng = KL_NUMBER_OF_RNG_SETTINGS - 1;
			}
			else
			{
				start_screen->settings.rng--;
			}
		}
		break;

	case KL_MENU_POINT_START_LEVEL:
		if (is_increasing)
		{
			if (start_screen->settings.start_level >= KL_MAX_START_LEVEL)
			{
				start_screen->settings.start_level = 0;
			}
			else
			{
				start_screen->settings.start_level++;
			}
		}
		else
		{
			if (start_screen->settings.start_level == 0)
			{
				start_screen->settings.start_level = KL_MAX_START_LEVEL;
			}
			else
			{
				start_screen->settings.start_level--;
			}
		}
		break;

	case KL_MENU_POINT_SPEED:
		if (is_increasing)
		{
			if (start_screen->settings.speed >= KL_NUMBER_OF_SPEED_SETTINGS)
			{
				start_screen->settings.speed = 0;
			}
			else
			{
				start_screen->settings.speed++;
			}
		}
		else
		{
			if (start_screen->settings.speed == 0)
			{
				start_screen->settings.speed = KL_NUMBER_OF_SPEED_SETTINGS - 1;
			}
			else
			{
				start_screen->settings.speed--;
			}
		}
		break;

	case KL_MENU_POINT_SHAPES:
		if (is_increasing)
		{
			start_screen->settings.shapes++;
			if (start_screen->settings.shapes >= KL_NUMBER_OF_SHAPES_SETTINGS)
			{
				start_screen->settings.shapes = 0;
			}
		}
		else
		{
			if (start_screen->settings.shapes == 0)
			{
				start_screen->settings.shapes = KL_NUMBER_OF_SHAPES_SETTINGS - 1;
			}
			else
			{
				start_screen->settings.shapes--;
			}
		}
		break;

	case KL_NUMBER_OF_MENU_POINTS:
		KL_UNREACHABLE();
	}
}

static void update_start_screen(const uint8_t pad)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	kl_start_screen_state *const start_screen = &globals.screen_state.start_screen;
	const bool is_up_pressed = pad & PAD_UP;
	const bool is_down_pressed = pad & PAD_DOWN;
	const bool is_left_pressed = pad & PAD_LEFT;
	const bool is_right_pressed = pad & PAD_RIGHT;

	if (is_up_pressed && !start_screen->was_up_pressed)
	{
		if (start_screen->current_menu_point == 0)
		{
			start_screen->current_menu_point = KL_NUMBER_OF_MENU_POINTS - 1;
		}
		else
		{
			start_screen->current_menu_point--;
		}
	}
	if (is_down_pressed && !start_screen->was_down_pressed)
	{
		start_screen->current_menu_point++;
		if (start_screen->current_menu_point >= KL_NUMBER_OF_MENU_POINTS)
		{
			start_screen->current_menu_point = 0;
		}
	}
	if (is_left_pressed && !start_screen->was_left_pressed)
	{
		change_setting(false);
	}
	if (is_right_pressed && !start_screen->was_right_pressed)
	{
		change_setting(true);
	}

	start_screen->was_up_pressed = is_up_pressed;
	start_screen->was_down_pressed = is_down_pressed;
	start_screen->was_left_pressed = is_left_pressed;
	start_screen->was_right_pressed = is_right_pressed;
	check_game_reset(pad);
}

static void update_game(const uint8_t pad, const bool was_start_pressed)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	if (game_screen->logic.visible_state.is_game_over)
	{
		check_game_reset(pad);
		return;
	}
	// The first paint can take a while, so we don't want to advance the game logic yet.
	const kl_timespan delta = game_screen->logic.is_first_paint ? 0 : 1;
	if (game_screen->logic.is_paused)
	{
		if (!was_start_pressed && globals.is_start_pressed)
		{
			game_screen->logic.is_paused = false;
		}
		return;
	}
	if (!was_start_pressed && globals.is_start_pressed)
	{
		game_screen->logic.is_paused = true;
		return;
	}
	game_screen->logic.next_auto_fall_time += delta;
	if (game_screen->logic.is_moving_manually)
	{
		game_screen->logic.next_manual_move_time += delta;
	}
	for (;;)
	{
		const kl_timespan auto_fall_interval = calculate_auto_fall_interval(game_screen->logic.visible_state.level);
		if (pad & (PAD_DOWN | PAD_LEFT | PAD_RIGHT))
		{
			const uint8_t manual_move_interval =
				game_screen->logic.current_manual_move_duration >= (KL_INITIAL_MANUAL_MOVE_INTERVAL * 3)
					? KL_FASTER_MANUAL_MOVE_INTERVAL
					: KL_INITIAL_MANUAL_MOVE_INTERVAL;
			if (!game_screen->logic.is_moving_manually)
			{
				game_screen->logic.is_moving_manually = true;
			}
			if (game_screen->logic.next_manual_move_time >= manual_move_interval)
			{
				if (pad & PAD_DOWN)
				{
					if (pad & (PAD_LEFT | PAD_RIGHT))
					{
						if (try_move(&game_screen->logic.visible_state, 0, 1))
						{
							game_screen->logic.push_down_distance++;
						}
					}
					else
					{
						if (fall_one_line(&game_screen->logic.visible_state, get_active_shape_subset(game_screen->logic.settings.shapes)))
						{
							game_screen->logic.push_down_distance++;
							game_screen->logic.next_auto_fall_time = 0;
						}
					}
				}
				if (pad & PAD_LEFT)
				{
					try_move(&game_screen->logic.visible_state, -1, 0);
				}
				if (pad & PAD_RIGHT)
				{
					try_move(&game_screen->logic.visible_state, 1, 0);
				}
				game_screen->logic.next_manual_move_time -= manual_move_interval;
				game_screen->logic.current_manual_move_duration += manual_move_interval;
			}
		}
		else
		{
			game_screen->logic.is_moving_manually = false;
			game_screen->logic.next_manual_move_time = KL_INITIAL_MANUAL_MOVE_INTERVAL;
			game_screen->logic.current_manual_move_duration = 0;
		}
		if (pad & PAD_A)
		{
			if (!game_screen->logic.is_rotate_right_button_down)
			{
				game_screen->logic.is_rotate_right_button_down = true;
				rotate_piece(&game_screen->logic.visible_state, false);
			}
		}
		else
		{
			game_screen->logic.is_rotate_right_button_down = false;
		}
		if (pad & PAD_B)
		{
			if (!game_screen->logic.is_rotate_left_button_down)
			{
				game_screen->logic.is_rotate_left_button_down = true;
				rotate_piece(&game_screen->logic.visible_state, true);
			}
		}
		else
		{
			game_screen->logic.is_rotate_left_button_down = false;
		}
		if (game_screen->logic.next_auto_fall_time >= auto_fall_interval)
		{
			fall_one_line(&game_screen->logic.visible_state, get_active_shape_subset(game_screen->logic.settings.shapes));
			game_screen->logic.next_auto_fall_time -= auto_fall_interval;
			continue;
		}
		break;
	}
}

static void update_logic(const uint8_t pad)
{
	const bool was_start_pressed = globals.is_start_pressed;
	const bool was_select_pressed = globals.is_select_pressed;
	globals.is_start_pressed = pad & PAD_START;
	globals.is_select_pressed = pad & PAD_SELECT;
	if (globals.current_screen == KL_SCREEN_START)
	{
		if (!was_select_pressed && globals.is_select_pressed)
		{
			toggle_settings();
		}
	}
	switch (globals.current_screen)
	{
	case KL_SCREEN_START:
		update_start_screen(pad);
		break;
	case KL_SCREEN_GAME:
		update_game(pad, was_start_pressed);
		break;
	}
}

static void handle_input(void)
{
	const uint8_t pad = pad_poll(0);
	const uint8_t pad_new = get_pad_new(0);
	update_logic(pad | pad_new);
}

static void flush_vram_update_list(void)
{
	if (globals.update_list_used > 0)
	{
		set_vram_update(globals.update_list);
	}
	// use gray_line for performance debugging
	// gray_line();
	ppu_wait_nmi();
	set_vram_update(nullptr);
	globals.update_list[0] = NT_UPD_EOF;
	globals.update_list_used = 0;
	globals.update_list_cycles = 0;
	++globals.frame_counter;
	handle_input();
}

static void wait_for_vram_update(void)
{
	if (!is_update_list_full())
	{
		return;
	}
	flush_vram_update_list();
}

static uint16_t calculate_bg_palette_entry_address(const uint8_t x, const uint8_t y)
{
	const uint16_t row_offset = (uint16_t)y * KL_NAMETABLE_ATTRIBUTE_TABLE_WIDTH;
	return (uint16_t)(NAMETABLE_A + KL_NAMETABLE_ATTRIBUTE_TABLE_OFFSET + row_offset + x);
}

typedef uint8_t kl_palette_entry;

/// @brief Changes the palette entry for a 32x32 (4x4 tiles) region of the background.
/// @param x The coordinate of the 32x32 region in the horizontal direction.
/// @param y The coordinate of the 32x32 region in the vertical direction.
/// @param entry The palette entry to set for the specified region. Contains four palette indices, 2 bits each. Use `make_bg_palette_entry` to create it.
static void set_bg_palette_entry(const uint8_t x, const uint8_t y, const kl_palette_entry entry)
{
	uint8_t *update = allocate_vram_update_dynamic_payload(1);
	const uint16_t address = calculate_bg_palette_entry_address(x, y);
	update[0] = NT_UPD_HORZ | (address >> 8);
	update[1] = (address & 0xFF);
	update[3] = entry;
	wait_for_vram_update();
}

static kl_palette_entry make_bg_palette_entry(const kl_palette top_left, const kl_palette top_right,
											  const kl_palette bottom_left, const kl_palette bottom_right)
{
	return (top_left & 0x03) | ((top_right & 0x03) << 2) | ((bottom_left & 0x03) << 4) | ((bottom_right & 0x03) << 6);
}

static kl_palette get_bg_palette_for_16x16_region_in_game(const uint8_t x, const uint8_t y)
{
	static const uint8_t statistics_numbers_begin_x = (KL_STATISTICS_SCREEN_POSITION_X + KL_MAX_PIECE_WIDTH + 2) / 2;
	if (y <= 1)
	{
		return KL_PALETTE_TEXT;
	}
	if (x == statistics_numbers_begin_x)
	{
		return KL_PALETTE_TEXT;
	}
	return KL_PALETTE_BLOCKS;
}

static kl_block_color_scheme get_block_color_scheme_on_level(const uint8_t level)
{
	static const kl_block_color_scheme schemes[] = {
		{0x11, 0x27}, {0x19, 0x22}, {0x15, 0x2A}, {0x13, 0x29}, {0x16, 0x2C}, {0x1A, 0x24}, {0x12, 0x28}, {0x17, 0x21}, {0x14, 0x2A}, {0x1C, 0x26}, {0x18, 0x22}, {0x1B, 0x25}, {0x11, 0x2A}, {0x19, 0x23}, {0x12, 0x27}, {0x17, 0x22}, {0x13, 0x2A}, {0x1A, 0x21}, {0x14, 0x2B}, {0x1B, 0x24}, {0x15, 0x2C}, {0x1C, 0x25}, {0x16, 0x28}, {0x18, 0x26}, {0x01, 0x26}, {0x06, 0x2C}, {0x02, 0x28}, {0x09, 0x25}, {0x04, 0x2A}, {0x07, 0x21}};
	const kl_block_color_scheme scheme = schemes[level % (sizeof(schemes) / sizeof(schemes[0]))];
	return scheme;
}

static void configure_bg_palette(void)
{
	if (globals.last_configured_bg_palette == globals.current_screen)
	{
		switch (globals.last_configured_bg_palette)
		{
		case KL_SCREEN_START:
			break;
		case KL_SCREEN_GAME:
		{
			const kl_block_color_scheme block_colors = get_block_color_scheme_on_level(globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing.level);
			if (globals.screen_state.game_screen.rendering.last_configured_block_colors.color_2 != block_colors.color_2 ||
				globals.screen_state.game_screen.rendering.last_configured_block_colors.color_3 != block_colors.color_3)
			{
				globals.screen_state.game_screen.rendering.last_configured_block_colors = block_colors;
				palette[KL_PALETTE_BLOCKS * 4 + 2] = block_colors.color_2;
				palette[KL_PALETTE_BLOCKS * 4 + 3] = block_colors.color_3;
				pal_bg(palette);
			}
			break;
		}
		}
		return;
	}
	globals.last_configured_bg_palette = globals.current_screen;
	for (uint8_t y = 0; y < (KL_SCREEN_HEIGHT_IN_TILES + 3) / 4; ++y)
	{
		for (uint8_t x = 0; x < (KL_SCREEN_WIDTH_IN_TILES + 3) / 4; ++x)
		{
			switch (globals.last_configured_bg_palette)
			{
			case KL_SCREEN_START:
				set_bg_palette_entry(x, y, make_bg_palette_entry(0, 0, 0, 0));
				break;

			case KL_SCREEN_GAME:
				set_bg_palette_entry(x, y, make_bg_palette_entry(get_bg_palette_for_16x16_region_in_game(x * 2, y * 2), get_bg_palette_for_16x16_region_in_game(x * 2 + 1, y * 2), get_bg_palette_for_16x16_region_in_game(x * 2, y * 2 + 1), get_bg_palette_for_16x16_region_in_game(x * 2 + 1, y * 2 + 1)));
				break;
			}
		}
	}
}

static void print_score(const uint16_t score)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	if (score == game_screen->rendering.last_score_printed)
	{
		return;
	}
	game_screen->rendering.last_score_printed = score;
	uint8_t *payload = write_vram_update_header_horizontally(12, 0, 1);
	payload[0] = 'S';
	payload[1] = 'c';
	payload[2] = 'o';
	payload[3] = 'r';
	payload[4] = 'e';
	payload[5] = ':';
	memset(&payload[6], ' ', 6);
	format_u16((char *)&payload[7], score);
	wait_for_vram_update();
}

static void print_level(const uint8_t level)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	KL_ASSERT(level <= KL_MAX_LEVEL);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	if (level == game_screen->rendering.last_level_printed)
	{
		return;
	}
	game_screen->rendering.last_level_printed = level;
	uint8_t *payload = write_vram_update_header_horizontally(12, KL_LEVEL_SCREEN_POSITION_X, KL_LEVEL_SCREEN_POSITION_Y);
	payload[0] = 'L';
	payload[1] = 'e';
	payload[2] = 'v';
	payload[3] = 'e';
	payload[4] = 'l';
	payload[5] = ':';
	memset(&payload[6], ' ', 6);
	format_u16((char *)&payload[7], level);
	wait_for_vram_update();
}

static void print_lines_cleared(const uint16_t lines_cleared)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	if (lines_cleared == game_screen->rendering.last_lines_cleared_printed)
	{
		return;
	}
	game_screen->rendering.last_lines_cleared_printed = lines_cleared;
	uint8_t *payload = write_vram_update_header_horizontally(12, KL_LINES_CLEARED_SCREEN_POSITION_X, KL_LINES_CLEARED_SCREEN_POSITION_Y);
	payload[0] = 'L';
	payload[1] = 'i';
	payload[2] = 'n';
	payload[3] = 'e';
	payload[4] = 's';
	payload[5] = ':';
	memset(&payload[6], ' ', 6);
	format_u16((char *)&payload[7], lines_cleared);
	wait_for_vram_update();
}

static void print_field_border_horizontally(const uint8_t y, const bool is_top)
{
	uint8_t *const payload = write_vram_update_header_horizontally(KL_FIELD_WIDTH + 2, KL_FIELD_SCREEN_POSITION_X - 1, y);
	payload[0] = is_top ? KL_TILE_CORNER_TOP_LEFT : KL_TILE_CORNER_BOTTOM_LEFT;
	for (uint8_t i = 1; i < (KL_FIELD_WIDTH + 1); ++i)
	{
		payload[i] = is_top ? KL_TILE_BORDER_HORIZONTAL_TOP : KL_TILE_BORDER_HORIZONTAL_BOTTOM;
	}
	payload[KL_FIELD_WIDTH + 1] = is_top ? KL_TILE_CORNER_TOP_RIGHT : KL_TILE_CORNER_BOTTOM_RIGHT;
	wait_for_vram_update();
}

static void print_field_border_vertically(const uint8_t x, const bool is_right)
{
	uint8_t payload_size;
	// For an unknown reason, payload size 13 doesn't work correctly. It rendered an extra character in a nonsensical position.
	const uint8_t payload_size_limit = 10;
	for (uint8_t i = KL_FIELD_INVISIBLE_ROWS; i < KL_FIELD_HEIGHT; i += payload_size)
	{
		payload_size = (KL_FIELD_HEIGHT - i);
		if (payload_size > payload_size_limit)
		{
			payload_size = payload_size_limit;
		}
		uint8_t *payload = write_vram_update_header_vertically(payload_size, x, KL_FIELD_SCREEN_POSITION_Y + i - KL_FIELD_INVISIBLE_ROWS + 1);
		for (uint8_t k = 0; k < payload_size; ++k)
		{
			payload[k] = is_right ? KL_TILE_BORDER_VERTICAL_RIGHT : KL_TILE_BORDER_VERTICAL_LEFT;
		}
		wait_for_vram_update();
	}
}

static void print_field_borders(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	print_field_border_horizontally(KL_FIELD_SCREEN_POSITION_Y, true);
	print_field_border_horizontally(KL_FIELD_SCREEN_POSITION_Y + KL_FIELD_HEIGHT - KL_FIELD_INVISIBLE_ROWS + 1, false);
	print_field_border_vertically(KL_FIELD_SCREEN_POSITION_X - 1, false);
	print_field_border_vertically(KL_FIELD_SCREEN_POSITION_X + KL_FIELD_WIDTH, true);
}

static void print_message(const kl_message message)
{
	KL_ASSERT(message >= KL_MESSAGE_NONE && message <= KL_MESSAGE_PAUSED);
	if (message == globals.last_message_printed)
	{
		return;
	}
	globals.last_message_printed = message;
	uint8_t *payload = write_vram_update_header_horizontally(11, KL_MESSAGE_POSITION_X, KL_MESSAGE_POSITION_Y);
	switch (message)
	{
	case KL_MESSAGE_NONE:
		memcpy(payload, "           ", 11);
		break;
	case KL_MESSAGE_START:
		memcpy(payload, "Press Start", 11);
		break;
	case KL_MESSAGE_GAME_OVER:
		memcpy(payload, " Game Over ", 11);
		break;
	case KL_MESSAGE_PAUSED:
		memcpy(payload, "  Paused   ", 11);
		break;
	}
	wait_for_vram_update();
}

static void print_high_score(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	if (globals.screen_state.start_screen.has_printed_high_score)
	{
		return;
	}
	kl_highscore_entry highscore;
	load_high_score(&highscore);
	globals.screen_state.start_screen.has_printed_high_score = true;
	uint8_t *payload = write_vram_update_header_horizontally(11, KL_HIGH_SCORE_POSITION_X, KL_HIGH_SCORE_POSITION_Y);
	payload[0] = 'H';
	payload[1] = 'i';
	payload[2] = 'g';
	payload[3] = 'h';
	payload[4] = ':';
	memset(&payload[5], ' ', 6);
	format_u16((char *)&payload[6], highscore.score);
	wait_for_vram_update();

	payload = write_vram_update_header_horizontally(10, KL_HIGH_SCORE_POSITION_X, KL_HIGH_SCORE_POSITION_Y + 1);
	payload[0] = 'L';
	payload[1] = 'e';
	payload[2] = 'v';
	payload[3] = 'e';
	payload[4] = 'l';
	payload[5] = ':';
	memset(&payload[6], ' ', 4);
	format_u16((char *)&payload[7], highscore.level);
	wait_for_vram_update();
}

static void erase_start_screen(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	for (uint8_t y = 0; y < KL_SCREEN_HEIGHT_IN_TILES; ++y)
	{
		for (uint8_t x = 0; x < KL_SCREEN_WIDTH_IN_TILES;)
		{
			uint8_t next_piece = KL_SCREEN_WIDTH_IN_TILES - x;
			if (next_piece > KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE)
			{
				next_piece = KL_MAX_VRAM_UPDATE_PAYLOAD_SIZE;
			}
			uint8_t *payload = write_vram_update_header_horizontally(next_piece, x, y);
			memset(payload, ' ', next_piece);
			wait_for_vram_update();
			x += next_piece;
		}
	}
}

static void print_menu_point(const kl_menu_point point)
{
	KL_ASSERT(point < KL_NUMBER_OF_MENU_POINTS);
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	kl_start_screen_state *start_screen_state = &globals.screen_state.start_screen;
	const uint8_t x = KL_SETTINGS_SCREEN_POSITION_X;
	const uint8_t y = KL_SETTINGS_SCREEN_POSITION_Y + (2 * point);

	if (start_screen_state->current_menu_point != start_screen_state->last_printed_point_highlight)
	{
		uint8_t *payload = write_vram_update_header_horizontally(2, x, y);
		payload[0] = (start_screen_state->current_menu_point == point) ? '>' : ' ';
		payload[1] = ' ';
		wait_for_vram_update();
	}

	switch (point)
	{
	case KL_MENU_POINT_RNG:
		if (start_screen_state->has_printed_rng_setting && (start_screen_state->last_printed_settings.rng == start_screen_state->settings.rng))
		{
			return;
		}
		start_screen_state->has_printed_rng_setting = true;
		start_screen_state->last_printed_settings.rng = start_screen_state->settings.rng;
		break;

	case KL_MENU_POINT_START_LEVEL:
		if (start_screen_state->last_printed_settings.start_level == start_screen_state->settings.start_level)
		{
			return;
		}
		start_screen_state->last_printed_settings.start_level = start_screen_state->settings.start_level;
		break;

	case KL_MENU_POINT_SPEED:
		if (start_screen_state->last_printed_settings.speed == start_screen_state->settings.speed)
		{
			return;
		}
		start_screen_state->last_printed_settings.speed = start_screen_state->settings.speed;
		break;

	case KL_MENU_POINT_SHAPES:
		if (start_screen_state->last_printed_settings.shapes == start_screen_state->settings.shapes)
		{
			return;
		}
		start_screen_state->last_printed_settings.shapes = start_screen_state->settings.shapes;
		break;

	default:
		KL_UNREACHABLE();
	}

	const uint8_t label_x = x + 2;
	switch (point)
	{
	case KL_MENU_POINT_RNG:
	{
		uint8_t *payload = write_vram_update_header_horizontally(11, label_x, y);
		payload[0] = 'R';
		payload[1] = 'N';
		payload[2] = 'G';
		payload[3] = ':';
		payload[4] = ' ';
		switch (start_screen_state->last_printed_settings.rng)
		{
		case KL_SETTING_RNG_RANDOM:
			memcpy(&payload[5], "Random", 6);
			break;
		case KL_SETTING_RNG_FAIR:
			memcpy(&payload[5], "Fair  ", 6);
			break;
		case KL_SETTING_RNG_BAD:
			memcpy(&payload[5], "Bad   ", 6);
			break;
		case KL_NUMBER_OF_RNG_SETTINGS:
			KL_UNREACHABLE();
		}
		break;
	}

	case KL_MENU_POINT_START_LEVEL:
	{
		uint8_t *payload = write_vram_update_header_horizontally(10, label_x, y);
		payload[0] = 'L';
		payload[1] = 'e';
		payload[2] = 'v';
		payload[3] = 'e';
		payload[4] = 'l';
		payload[5] = ':';
		memset(&payload[6], ' ', 4);
		format_u16((char *)&payload[7], start_screen_state->settings.start_level);
		break;
	}

	case KL_MENU_POINT_SPEED:
	{
		uint8_t *payload = write_vram_update_header_horizontally(13, label_x, y);
		payload[0] = 'S';
		payload[1] = 'p';
		payload[2] = 'e';
		payload[3] = 'e';
		payload[4] = 'd';
		payload[5] = ':';
		payload[6] = ' ';
		switch (start_screen_state->last_printed_settings.speed)
		{
		case KL_SPEED_SETTING_NORMAL:
			memcpy(&payload[7], "Normal", 6);
			break;
		case KL_SPEED_SETTING_FAST:
			memcpy(&payload[7], "Fast  ", 6);
			break;
		case KL_SPEED_SETTING_CONSTANT:
			memcpy(&payload[7], "Const ", 6);
			break;
		default:
			KL_UNREACHABLE();
		}
		break;
	}

	case KL_MENU_POINT_SHAPES:
	{
		uint8_t *payload = write_vram_update_header_horizontally(13, label_x, y);
		payload[0] = 'S';
		payload[1] = 'h';
		payload[2] = 'a';
		payload[3] = 'p';
		payload[4] = 'e';
		payload[5] = ':';
		payload[6] = ' ';
		switch (start_screen_state->last_printed_settings.shapes)
		{
		case KL_SHAPES_SETTING_CLASSIC:
			memcpy(&payload[7], "Tetris", 6);
			break;
		case KL_SHAPES_SETTING_CRAZY:
			memcpy(&payload[7], "Crazy ", 6);
			break;
		default:
			KL_UNREACHABLE();
		}
		break;
	}

	default:
		KL_UNREACHABLE();
	}

	wait_for_vram_update();
}

static void print_settings(void)
{
	for (uint8_t i = 0; i < KL_NUMBER_OF_MENU_POINTS; ++i)
	{
		print_menu_point((kl_menu_point)i);
	}
	KL_ASSERT(globals.current_screen == KL_SCREEN_START);
	globals.screen_state.start_screen.last_printed_point_highlight = globals.screen_state.start_screen.current_menu_point;
}

static void print_start_screen(void)
{
	print_message(KL_MESSAGE_START);
	print_high_score();
	print_settings();
}

static void print_game_over(void)
{
	print_message(KL_MESSAGE_GAME_OVER);
}

static void erase_message(void)
{
	print_message(KL_MESSAGE_NONE);
}

static bool is_shape_equal(const kl_shape *a, const kl_shape *b)
{
	for (uint8_t i = 0; i < (sizeof(a->rows) / sizeof(a->rows[0])); ++i)
	{
		for (uint8_t j = 0; j < (sizeof(a->rows[i].cells) / sizeof(a->rows[i].cells[0])); ++j)
		{
			if (a->rows[i].cells[j] != b->rows[i].cells[j])
			{
				return false;
			}
		}
	}
	return true;
}

static bool is_falling_piece_equal(const kl_falling_piece *a, const kl_falling_piece *b)
{
	return a->x == b->x && a->y == b->y && a->design == b->design && is_shape_equal(&a->shape, &b->shape);
}

static bool update_field_including_falling_piece(const kl_visible_state *visible)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	KL_ASSERT(visible->falling_piece.design != KL_DESIGNED_FIELD_CELL_EMPTY);
	if (is_falling_piece_equal(&game_screen->rendering.last_falling_piece_on_screen, &visible->falling_piece))
	{
		return false;
	}
	game_screen->rendering.last_falling_piece_on_screen = visible->falling_piece;
	game_screen->rendering.field_including_falling_piece = visible->field;
	// Overlay the falling piece onto the field including the falling piece
	for (uint8_t j = 0; j < KL_MAX_PIECE_HEIGHT; ++j)
	{
		for (uint8_t i = 0; i < KL_MAX_PIECE_WIDTH; ++i)
		{
			if (visible->falling_piece.shape.rows[j].cells[i])
			{
				KL_ASSERT(visible->falling_piece.x + i < KL_FIELD_WIDTH);
				KL_ASSERT(visible->falling_piece.y + j < KL_FIELD_HEIGHT);
				write_row_cell(&game_screen->rendering.field_including_falling_piece.rows[visible->falling_piece.y + j], visible->falling_piece.x + i, visible->falling_piece.design);
			}
		}
	}
	return true;
}

static void print_field(const kl_visible_state *visible)
{
	if (!update_field_including_falling_piece(visible))
	{
		return;
	}
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	for (int8_t j = KL_FIELD_HEIGHT - 1; j >= KL_FIELD_INVISIBLE_ROWS; --j)
	{
		const kl_field_row *current_row = &game_screen->rendering.field_including_falling_piece.rows[j];
		const kl_field_row *last_row = &game_screen->rendering.last_field_on_screen.rows[j];
		// Optimization: is_row_equal is much faster than checking each cell individually. Most of the time, rows will not have changed.
		if (is_row_equal(current_row, last_row))
		{
			continue;
		}
		uint8_t i = 0;
		while (i < KL_FIELD_WIDTH)
		{
			if (read_row_cell(current_row, i) == read_row_cell(last_row, i))
			{
				++i;
			}
			else
			{
				const uint8_t start = i;
				while (i < KL_FIELD_WIDTH &&
					   read_row_cell(current_row, i) != read_row_cell(last_row, i))
				{
					++i;
				}
				const uint8_t end = i;
				uint8_t *payload = write_vram_update_header_horizontally(end - start, KL_FIELD_SCREEN_POSITION_X + start, KL_FIELD_SCREEN_POSITION_Y + j - KL_FIELD_INVISIBLE_ROWS + 1);
				for (uint8_t offset = 0; offset < end - start; ++offset)
				{
					const kl_designed_field_cell design = read_row_cell(current_row, start + offset);
					payload[offset] = get_tile_for_block_design(design);
				}
				wait_for_vram_update();
			}
		}
	}
	game_screen->rendering.last_field_on_screen = game_screen->rendering.field_including_falling_piece;
}

static void print_piece(const uint8_t positionX, const uint8_t positionY, const kl_shape_type shape)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	KL_ASSERT(shape < KL_SHAPE_COUNT);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	uint8_t outputY = 0;
	create_shape(&game_screen->rendering.piece_printing, &game_screen->rendering.piece_printing_design, shape);
	game_screen->rendering.piece_printing_tile = get_tile_for_block_design(game_screen->rendering.piece_printing_design);
	for (uint8_t y = 0; y < KL_MAX_PIECE_HEIGHT; ++y)
	{
		// skip the first (empty) row of the line shape
		if (is_row_empty(&game_screen->rendering.piece_printing, y))
		{
			continue;
		}
		uint8_t *payload = write_vram_update_header_horizontally(KL_MAX_PIECE_WIDTH, positionX, positionY + outputY);
		for (uint8_t x = 0; x < KL_MAX_PIECE_WIDTH; ++x)
		{
			payload[x] = game_screen->rendering.piece_printing.rows[y].cells[x] ? game_screen->rendering.piece_printing_tile : ' ';
		}
		wait_for_vram_update();
		++outputY;
	}
	// Clear the remaining rows of the piece area to ensure no leftover blocks are displayed.
	for (; outputY < KL_MAX_PIECE_HEIGHT; ++outputY)
	{
		uint8_t *payload = write_vram_update_header_horizontally(KL_MAX_PIECE_WIDTH, positionX, positionY + outputY);
		memset(payload, ' ', KL_MAX_PIECE_WIDTH);
		wait_for_vram_update();
	}
}

static void print_next_piece(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	const kl_visible_state *const visible = &game_screen->rendering.visible_state_snapshot_for_printing;
	if (visible->next_piece.value == game_screen->rendering.last_next_piece_on_screen.value)
	{
		return;
	}
	game_screen->rendering.last_next_piece_on_screen = visible->next_piece;
	const kl_active_shape_subset *const active_shapes = get_active_shape_subset(game_screen->logic.settings.shapes);
	print_piece(KL_NEXT_PIECE_SCREEN_POSITION_X, KL_NEXT_PIECE_SCREEN_POSITION_Y,
				active_shapes->types[game_screen->rendering.last_next_piece_on_screen.value]);
}

static void print_statistics_legend(const kl_active_shape_subset *const active_shapes)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	for (uint8_t i = 0; i < KL_ACTIVE_SHAPE_SUBSET_SIZE; ++i)
	{
		print_piece(KL_STATISTICS_SCREEN_POSITION_X, KL_STATISTICS_SCREEN_POSITION_Y + (i * 3), active_shapes->types[i]);
	}
}

static void print_piece_count(const kl_active_shape_index piece_type, const uint16_t count)
{
	KL_ASSERT(piece_type.value < KL_ACTIVE_SHAPE_SUBSET_SIZE);
	uint8_t *payload = write_vram_update_header_horizontally(2, KL_STATISTICS_SCREEN_POSITION_X + KL_MAX_PIECE_WIDTH + 1, KL_STATISTICS_SCREEN_POSITION_Y + (piece_type.value * 3));
	memset(payload, ' ', 2);
	const uint16_t count_to_print = count > 99 ? 99 : count;
	format_u16((char *)&payload[0], count_to_print);
	wait_for_vram_update();
}

static void print_statistics(void)
{
	KL_ASSERT(globals.current_screen == KL_SCREEN_GAME);
	kl_game_screen_state *const game_screen = &globals.screen_state.game_screen;
	const kl_statistics *const statistics = &game_screen->rendering.visible_state_snapshot_for_printing.statistics;
	for (uint8_t i = 0; i < KL_ACTIVE_SHAPE_SUBSET_SIZE; ++i)
	{
		if (statistics->pieces_spawned[i] == game_screen->rendering.last_statistics_on_screen.pieces_spawned[i])
		{
			continue;
		}
		game_screen->rendering.last_statistics_on_screen.pieces_spawned[i] = statistics->pieces_spawned[i];
		print_piece_count(make_active_shape_index(i), statistics->pieces_spawned[i]);
	}
}

static void print_game_screen(void)
{
	switch (globals.current_screen)
	{
	case KL_SCREEN_START:
		KL_UNREACHABLE();

	case KL_SCREEN_GAME:
		if (globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing.is_game_over)
		{
			print_game_over();
		}
		else if (globals.screen_state.game_screen.logic.is_paused)
		{
			print_message(KL_MESSAGE_PAUSED);
		}
		else
		{
			erase_message();
		}
		break;
	}
	if (!globals.screen_state.game_screen.rendering.has_printed_fixed_elements)
	{
		erase_start_screen();
		print_field_borders();
		print_statistics_legend(get_active_shape_subset(globals.screen_state.game_screen.logic.settings.shapes));
		globals.screen_state.game_screen.rendering.has_printed_fixed_elements = true;
	}
	print_score(globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing.score);
	print_level(globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing.level);
	print_lines_cleared(globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing.lines_cleared);
	print_field(&globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing);
	print_next_piece();
	print_statistics();
	globals.screen_state.game_screen.logic.is_first_paint = false;
}

static void clear_last_field_on_screen(void)
{
	memset(&globals.screen_state.game_screen.rendering.last_field_on_screen, 0xff, sizeof(globals.screen_state.game_screen.rendering.last_field_on_screen));
}

int main(void)
{
	music_init(TestMusic3_music_data);
	music_play(0);
	ppu_off();
	pal_bg(palette);
	ppu_on_all();
	clear_last_field_on_screen();
	globals.screen_state.game_screen.rendering.last_next_piece_on_screen.value = KL_ACTIVE_SHAPE_SUBSET_SIZE;
	globals.screen_state.start_screen.last_printed_point_highlight = KL_NUMBER_OF_MENU_POINTS;
	globals.screen_state.start_screen.last_printed_settings.start_level = 0xff;
	globals.screen_state.start_screen.last_printed_settings.rng = KL_SETTING_RNG_COUNT;
	globals.screen_state.start_screen.last_printed_settings.speed = 0xff;
	globals.screen_state.start_screen.last_printed_settings.shapes = KL_NUMBER_OF_SHAPES_SETTINGS;
	while (1)
	{
		switch (globals.current_screen)
		{
		case KL_SCREEN_START:
			break;
		case KL_SCREEN_GAME:
			globals.screen_state.game_screen.rendering.visible_state_snapshot_for_printing = globals.screen_state.game_screen.logic.visible_state;
			break;
		}
		configure_bg_palette();
		switch (globals.current_screen)
		{
		case KL_SCREEN_START:
			print_start_screen();
			break;
		case KL_SCREEN_GAME:
			print_game_screen();
			break;
		}
		flush_vram_update_list();
	}
}
