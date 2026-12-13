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

unsigned char i;

const unsigned char text_roxi[] = "Hello Roxi!";
const unsigned char text_nes[] = "Hello NES!!";

unsigned char update_list[] = {
	NT_UPD_HORZ | (NTADR_A(6, 14) >> 8), NTADR_A(6, 14) & 0xff,
	11, 'H', 'e', 'l', 'l', 'o', ' ', 'R', 'o', 'x', 'i', '!',
	NT_UPD_EOF};

const unsigned char palette[] = {
	BLACK, DK_GY, LT_GY, WHITE,
	0, 0, 0, 0,
	0, 0, 0, 0,
	0, 0, 0, 0};

void main(void)
{
	ppu_off(); // screen off

	pal_bg(palette); //	load the BG palette

	// set a starting point on the screen
	// vram_adr(NTADR_A(x,y));
	vram_adr(NTADR_A(6, 14)); // screen is 32 x 30 tiles

	vram_write(text_roxi, sizeof(text_roxi) - 1);

	// vram_adr and vram_put only work with screen off
	// NOTE, you could replace everything between i = 0; and here with...
	// vram_write(text,sizeof(text));
	// does the same thing

	ppu_on_all(); //	turn on screen

	i = 0;
	while (1)
	{
		ppu_wait_nmi(); // wait one frame
		++i;
		if (i == 60) // update once per second
		{
			update_list[3] = 'H';
			update_list[4] = 'e';
			update_list[5] = 'l';
			update_list[6] = 'l';
			update_list[7] = 'o';
			update_list[8] = ' ';
			update_list[9] = 'N';
			update_list[10] = 'E';
			update_list[11] = 'S';
			update_list[12] = '!';
			update_list[13] = '!';
			i = 0;
			set_vram_update(update_list);
		}
		else
		{
			set_vram_update(NULL);
		}
	}
}
