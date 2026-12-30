#![no_std]
#![no_main]

use core::panic::PanicInfo;
use core::ptr::{read_volatile, write_volatile};

const PPUCTRL: *mut u8 = 0x2000 as *mut u8;
const PPUMASK: *mut u8 = 0x2001 as *mut u8;
const PPUSTATUS: *const u8 = 0x2002 as *const u8;
const PPUSCROLL: *mut u8 = 0x2005 as *mut u8;
const PPUADDR: *mut u8 = 0x2006 as *mut u8;
const PPUDATA: *mut u8 = 0x2007 as *mut u8;

// The tiles in Alpha.chr are laid out in ASCII order.
#[used]
#[link_section = ".chr_rom"]
static CHR: [u8; 8192] = *include_bytes!("../Alpha.chr");

const PALETTE: [u8; 4] = [0x0f, 0x00, 0x10, 0x30];
const MESSAGE: &[u8] = b"HELLO FROM RUST!";

fn wait_vblank() {
    unsafe { while read_volatile(PPUSTATUS) & 0x80 == 0 {} }
}

fn set_ppu_addr(addr: u16) {
    unsafe {
        read_volatile(PPUSTATUS);
        write_volatile(PPUADDR, (addr >> 8) as u8);
        write_volatile(PPUADDR, addr as u8);
    }
}

#[no_mangle]
pub extern "C" fn main() -> i32 {
    unsafe {
        write_volatile(PPUCTRL, 0);
        write_volatile(PPUMASK, 0);
    }
    wait_vblank();

    set_ppu_addr(0x3f00);
    for &color in PALETTE.iter() {
        unsafe { write_volatile(PPUDATA, color) };
    }

    // Power-on VRAM contents are undefined: blank the tiles, then the 64 attribute bytes.
    set_ppu_addr(0x2000);
    for _ in 0..960u16 {
        unsafe { write_volatile(PPUDATA, b' ') };
    }
    for _ in 0..64u8 {
        unsafe { write_volatile(PPUDATA, 0) };
    }

    // Row 14, column 8 of nametable A.
    set_ppu_addr(0x2000 + 14 * 32 + 8);
    for &c in MESSAGE.iter() {
        unsafe { write_volatile(PPUDATA, c) };
    }

    unsafe {
        read_volatile(PPUSTATUS);
        write_volatile(PPUSCROLL, 0);
        write_volatile(PPUSCROLL, 0);
        write_volatile(PPUMASK, 0x0a);
    }

    loop {}
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    loop {}
}
