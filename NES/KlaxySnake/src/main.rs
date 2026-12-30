#![no_std]
#![no_main]

use core::panic::PanicInfo;
use core::ptr::{read_volatile, write_volatile};

// NES PPU register addresses.
const PPU_CTRL: *mut u8 = 0x2000 as *mut u8;
const PPU_MASK: *mut u8 = 0x2001 as *mut u8;
const PPU_STATUS: *const u8 = 0x2002 as *const u8;
const PPU_SCROLL: *mut u8 = 0x2005 as *mut u8;
const PPU_ADDR: *mut u8 = 0x2006 as *mut u8;
const PPU_DATA: *mut u8 = 0x2007 as *mut u8;

const PPU_STATUS_VBLANK: u8 = 0x80;
const PPU_MASK_SHOW_BACKGROUND: u8 = 0x0a;
const PPU_CTRL_DISABLED: u8 = 0;
const PPU_MASK_DISABLED: u8 = 0;
const PPU_SCROLL_RESET: u8 = 0;
const PPU_ADDR_HIGH_BYTE_SHIFT: u32 = 8;
const PPU_STATUS_NOT_IN_VBLANK: u8 = 0;

const PALETTE_BACKGROUND_ADDRESS: u16 = 0x3f00;
const NAMETABLE_A_ADDRESS: u16 = 0x2000;
const NAMETABLE_WIDTH: u16 = 32;
const NAMETABLE_TILE_COUNT: u16 = 960;
const NAMETABLE_ATTRIBUTE_COUNT: u8 = 64;
const BLANK_TILE_INDEX: u8 = b' ';
const PALETTE_ATTRIBUTE_CLEAR: u8 = 0;
const CHR_ROM_SIZE: usize = 8192;

// The tiles in Alpha.chr are laid out in ASCII order.
#[used]
#[link_section = ".chr_rom"]
static CHR: [u8; CHR_ROM_SIZE] = *include_bytes!("../Alpha.chr");

const PALETTE_LENGTH: usize = 4;
const PALETTE_UNIVERSAL_BLACK: u8 = 0x0f;
const PALETTE_GRAY: u8 = 0x00;
const PALETTE_DARK_BLUE: u8 = 0x10;
const PALETTE_WHITE: u8 = 0x30;
const PALETTE: [u8; PALETTE_LENGTH] = [
    PALETTE_UNIVERSAL_BLACK,
    PALETTE_GRAY,
    PALETTE_DARK_BLUE,
    PALETTE_WHITE,
];
const FRAME_COUNT_ROW: u8 = 14;
const FRAME_COUNT_COLUMN: u8 = 8;
const FRAME_COUNT_LABEL: &[u8] = b"FRAME ";
const FRAME_COUNT_DIGITS: usize = 5;
const ASCII_ZERO: u8 = b'0';
const ASCII_NINE: u8 = b'9';

fn wait_vblank() {
    // I/O: poll PPU_STATUS until the vertical blank flag is set.
    unsafe { while read_volatile(PPU_STATUS) & PPU_STATUS_VBLANK == PPU_STATUS_NOT_IN_VBLANK {} }
}

fn set_ppu_addr(addr: u16) {
    unsafe {
        // I/O: reset the PPU address latch and write the address MSB, then LSB.
        read_volatile(PPU_STATUS);
        write_volatile(PPU_ADDR, (addr >> PPU_ADDR_HIGH_BYTE_SHIFT) as u8);
        write_volatile(PPU_ADDR, addr as u8);
    }
}

fn disable_rendering() {
    unsafe {
        // I/O: disable rendering while initializing PPU memory.
        write_volatile(PPU_CTRL, PPU_CTRL_DISABLED);
        write_volatile(PPU_MASK, PPU_MASK_DISABLED);
    }
}

fn write_palette() {
    // I/O: write the background palette to PPU memory.
    set_ppu_addr(PALETTE_BACKGROUND_ADDRESS);
    for &color in PALETTE.iter() {
        unsafe { write_volatile(PPU_DATA, color) };
    }
}

fn clear_nametable() {
    // Power-on VRAM contents are undefined: blank the tiles, then clear the attribute bytes.
    set_ppu_addr(NAMETABLE_A_ADDRESS);
    // I/O: fill nametable tile indices with the blank tile.
    for _ in 0..NAMETABLE_TILE_COUNT {
        unsafe { write_volatile(PPU_DATA, BLANK_TILE_INDEX) };
    }
    // I/O: clear all nametable attribute bytes.
    for _ in 0..NAMETABLE_ATTRIBUTE_COUNT {
        unsafe { write_volatile(PPU_DATA, PALETTE_ATTRIBUTE_CLEAR) };
    }
}

struct TileIndex(u8);

struct TileCoordinates {
    row: u8,
    column: u8,
}

impl TileCoordinates {
    fn new(row: u8, column: u8) -> Self {
        Self { row, column }
    }
}

fn write_tiles<I: Iterator<Item = TileIndex>>(coords: TileCoordinates, tiles: I) {
    set_ppu_addr(NAMETABLE_A_ADDRESS + coords.row as u16 * NAMETABLE_WIDTH + coords.column as u16);
    for tile in tiles {
        unsafe { write_volatile(PPU_DATA, tile.0) };
    }
}

fn write_frame_count_label() {
    write_tiles(
        TileCoordinates::new(FRAME_COUNT_ROW, FRAME_COUNT_COLUMN),
        FRAME_COUNT_LABEL.iter().copied().map(TileIndex),
    );
}

fn write_frame_count(digits: &[u8; FRAME_COUNT_DIGITS]) {
    write_tiles(
        TileCoordinates::new(
            FRAME_COUNT_ROW,
            FRAME_COUNT_COLUMN + FRAME_COUNT_LABEL.len() as u8,
        ),
        digits.iter().copied().map(TileIndex),
    );
}

fn reset_scroll() {
    unsafe {
        // PPU address writes also change the scroll state.
        read_volatile(PPU_STATUS);
        write_volatile(PPU_SCROLL, PPU_SCROLL_RESET);
        write_volatile(PPU_SCROLL, PPU_SCROLL_RESET);
    }
}

fn increment_frame_count(digits: &mut [u8; FRAME_COUNT_DIGITS]) {
    for digit in digits.iter_mut().rev() {
        if *digit != ASCII_NINE {
            *digit += 1;
            break;
        }
        *digit = ASCII_ZERO;
    }
}

#[no_mangle]
pub extern "C" fn main() -> i32 {
    disable_rendering();
    wait_vblank();
    write_palette();
    clear_nametable();
    write_frame_count_label();
    let mut frame_count = [ASCII_ZERO; FRAME_COUNT_DIGITS];
    write_frame_count(&frame_count);
    reset_scroll();
    unsafe { write_volatile(PPU_MASK, PPU_MASK_SHOW_BACKGROUND) };

    loop {
        increment_frame_count(&mut frame_count);
        wait_vblank();
        write_frame_count(&frame_count);
        reset_scroll();
    }
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    loop {}
}
