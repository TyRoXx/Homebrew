/*	simple Hello World, for cc65, for NES
 *  writing to the screen with rendering disabled
 *	using neslib
 *	Doug Fraker 2018
 */

#include "LIB/neslib.h"
#include "LIB/nesdoug.h"

#define BLACK 0x0f
#define DK_GY 0x00
#define LT_GY 0x10
#define WHITE 0x30
// there's some oddities in the palette code, black must be 0x0f, white must be 0x30

#pragma bss - name(push, "ZEROPAGE")

// GLOBAL VARIABLES
// all variables should be global for speed
// zeropage global is even faster

unsigned short frame_counter = 0;
unsigned short decimal_value;

const unsigned char text_counter[] = "00000      ";

unsigned char update_list[] = {
	NT_UPD_HORZ | (NTADR_A(6, 14) >> 8), NTADR_A(6, 14) & 0xff,
	11, '0', '0', '0', '0', '0', ' ', ' ', ' ', ' ', ' ', ' ',
	NT_UPD_EOF};

const unsigned char palette[] = {
	BLACK, DK_GY, LT_GY, WHITE,
	0, 0, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0};

void main(void)
{
	ppu_off();		 // screen off
	pal_bg(palette); //	load the BG palette
	ppu_on_all();	 //	turn on screen

	while (1)
	{
		ppu_wait_nmi(); // wait one frame
		++frame_counter;
		decimal_value = frame_counter;
		update_list[7] = '0' + decimal_value % 10;
		decimal_value /= 10;
		update_list[6] = '0' + decimal_value % 10;
		decimal_value /= 10;
		update_list[5] = '0' + decimal_value % 10;
		decimal_value /= 10;
		update_list[4] = '0' + decimal_value % 10;
		decimal_value /= 10;
		update_list[3] = '0' + decimal_value % 10;
		update_list[8] = ' ';
		update_list[9] = ' ';
		update_list[10] = ' ';
		update_list[11] = ' ';
		update_list[12] = ' ';
		update_list[13] = ' ';
		set_vram_update(update_list);
	}
}
