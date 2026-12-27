#![no_std]
#![no_main]

mod game;

use core::mem::MaybeUninit;
use core::panic::PanicInfo;
use core::ptr::{addr_of, addr_of_mut, read_volatile, write_bytes, write_volatile};
use game::{Game, HighScore, MenuItem, RandomMode, HEIGHT, VISIBLE_ROWS, WIDTH};

const PPUCTRL: *mut u8 = 0x2000 as *mut u8;
const PPUMASK: *mut u8 = 0x2001 as *mut u8;
const PPUSTATUS: *const u8 = 0x2002 as *const u8;
const PPUSCROLL: *mut u8 = 0x2005 as *mut u8;
const PPUADDR: *mut u8 = 0x2006 as *mut u8;
const PPUDATA: *mut u8 = 0x2007 as *mut u8;
const JOY1: *mut u8 = 0x4016 as *mut u8;
const SCREEN_SIZE: usize = 32 * 30;
const MAX_TILES_PER_VBLANK: usize = 39;
const MAX_RUNS_PER_VBLANK: usize = 3;
const MAX_TILES_PER_RUN: usize = 13;

const COLOR_BLACK: u8 = 0x0f;
const COLOR_DARK_GRAY: u8 = 0x00;
const COLOR_LIGHT_GRAY: u8 = 0x10;
const COLOR_WHITE: u8 = 0x30;
const TILE_BLOCK_0: u8 = 0x80;
const TILE_RIGHT: u8 = 0x81;
const TILE_BOTTOM: u8 = 0x82;
const TILE_BOTTOM_RIGHT: u8 = 0x83;
const TILE_BOTTOM_LEFT: u8 = 0x84;
const TILE_LEFT: u8 = 0x85;
const TILE_TOP_LEFT: u8 = 0x86;
const TILE_TOP_RIGHT: u8 = 0x87;
const TILE_TOP: u8 = 0x88;
const TILE_BLOCK_1: u8 = 0x89;
const TILE_BLOCK_2: u8 = 0x8a;
const TILE_FIELD_BG: u8 = 0x8b;

const PALETTE: [u8; 16] = [
    COLOR_BLACK,
    COLOR_DARK_GRAY,
    COLOR_LIGHT_GRAY,
    COLOR_WHITE,
    COLOR_BLACK,
    COLOR_WHITE,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
    0,
];

const BLOCK_SCHEMES: [(u8, u8); 30] = [
    (0x11, 0x27),
    (0x19, 0x22),
    (0x15, 0x2a),
    (0x13, 0x29),
    (0x16, 0x2c),
    (0x1a, 0x24),
    (0x12, 0x28),
    (0x17, 0x21),
    (0x14, 0x2a),
    (0x1c, 0x26),
    (0x18, 0x22),
    (0x1b, 0x25),
    (0x11, 0x2a),
    (0x19, 0x23),
    (0x12, 0x27),
    (0x17, 0x22),
    (0x13, 0x2a),
    (0x1a, 0x21),
    (0x14, 0x2b),
    (0x1b, 0x24),
    (0x15, 0x2c),
    (0x1c, 0x25),
    (0x16, 0x28),
    (0x18, 0x26),
    (0x01, 0x26),
    (0x06, 0x2c),
    (0x02, 0x28),
    (0x09, 0x25),
    (0x04, 0x2a),
    (0x07, 0x21),
];

#[repr(C)]
#[derive(Clone, Copy)]
struct SavedGame {
    version: u16,
    high_score: u16,
    level: u8,
}

#[used]
#[link_section = ".prg_ram"]
static mut SAVED_GAME: SavedGame = SavedGame {
    version: 0,
    high_score: 0,
    level: 0,
};

#[used]
#[link_section = ".chr_rom"]
static CHR: [u8; 8192] = *include_bytes!("../Alpha.chr");

#[link_section = ".prg_ram"]
static mut SCREEN: [u8; SCREEN_SIZE] = [0; SCREEN_SIZE];
#[link_section = ".prg_ram"]
static mut LAST_SCREEN: [u8; SCREEN_SIZE] = [0; SCREEN_SIZE];
static mut GAME: MaybeUninit<Game> = MaybeUninit::uninit();

fn wait_vblank() {
    unsafe {
        while read_volatile(PPUSTATUS) & 0x80 != 0 {}
        while read_volatile(PPUSTATUS) & 0x80 == 0 {}
    }
}

fn set_ppu_addr(addr: u16) {
    unsafe {
        read_volatile(PPUSTATUS);
        write_volatile(PPUADDR, (addr >> 8) as u8);
        write_volatile(PPUADDR, addr as u8);
    }
}

fn write_palette() {
    set_ppu_addr(0x3f00);
    unsafe {
        for color in PALETTE {
            write_volatile(PPUDATA, color);
        }
    }
}

fn setup_start_attributes() {
    for y in 0..8usize {
        for x in 0..8usize {
            set_ppu_addr(0x23c0 + (y * 8 + x) as u16);
            unsafe { write_volatile(PPUDATA, 0) };
        }
    }
}

fn setup_game_attributes() {
    for y in 0..8usize {
        for x in 0..8usize {
            let text_palette = |tile_x: usize, tile_y: usize| {
                let region_x = tile_x / 2;
                let region_y = tile_y / 2;
                region_y <= 1 || region_x == 3
            };
            let tl = if text_palette(x * 4, y * 4) { 0 } else { 1 };
            let tr = if text_palette(x * 4 + 2, y * 4) { 0 } else { 1 };
            let bl = if text_palette(x * 4, y * 4 + 2) { 0 } else { 1 };
            let br = if text_palette(x * 4 + 2, y * 4 + 2) {
                0
            } else {
                1
            };
            let value = tl | (tr << 2) | (bl << 4) | (br << 6);
            set_ppu_addr(0x23c0 + (y * 8 + x) as u16);
            unsafe { write_volatile(PPUDATA, value) };
        }
    }
}

fn clear_nametable() {
    set_ppu_addr(0x2000);
    unsafe {
        for _ in 0..SCREEN_SIZE {
            write_volatile(PPUDATA, b' ');
        }
        for _ in 0..64 {
            write_volatile(PPUDATA, 0);
        }
    }
}

fn paint_screen() {
    set_ppu_addr(0x2000);
    unsafe {
        for tile in 0..SCREEN_SIZE {
            write_volatile(PPUDATA, SCREEN[tile]);
            LAST_SCREEN[tile] = SCREEN[tile];
        }
    }
}

fn read_controller() -> u8 {
    let mut pad = 0u8;
    unsafe {
        write_volatile(JOY1, 1);
        write_volatile(JOY1, 0);
        for bit in 0..8 {
            pad |= (read_volatile(JOY1) & 1) << bit;
        }
    }
    pad
}

fn load_high_score() -> HighScore {
    let saved = unsafe { read_volatile(addr_of!(SAVED_GAME)) };
    if saved.version <= 1 {
        HighScore {
            score: saved.high_score,
            level: if saved.version == 0 { 0 } else { saved.level },
        }
    } else {
        HighScore::default()
    }
}

fn save_high_score(score: HighScore) {
    unsafe {
        write_volatile(
            addr_of_mut!(SAVED_GAME),
            SavedGame {
                version: 1,
                high_score: score.score,
                level: score.level,
            },
        );
    }
}

fn put(x: usize, y: usize, tile: u8) {
    if x < 32 && y < 30 {
        unsafe { SCREEN[y * 32 + x] = tile };
    }
}

fn text(x: usize, y: usize, value: &[u8]) {
    for (offset, byte) in value.iter().enumerate() {
        put(x + offset, y, *byte);
    }
}

fn number(x: usize, y: usize, value: u16, width: usize) {
    let mut digits = [b'0'; 5];
    let mut n = value;
    for index in (0..5).rev() {
        digits[index] = b'0' + (n % 10) as u8;
        n /= 10;
    }
    let start = 5usize.saturating_sub(width);
    let mut written = false;
    for index in start..5 {
        if digits[index] != b'0' || index == 4 || written {
            put(x + index - start, y, digits[index]);
            written = true;
        } else {
            put(x + index - start, y, b' ');
        }
    }
}

fn block_tile(design: u8) -> u8 {
    match design {
        1 => TILE_BLOCK_0,
        2 => TILE_BLOCK_1,
        3 => TILE_BLOCK_2,
        _ => TILE_FIELD_BG,
    }
}

fn draw_piece(x: usize, y: usize, shape: u8, design: u8) {
    let rows = Game::shape_tiles(shape);
    for row in 0..4 {
        for col in 0..4 {
            put(
                x + col,
                y + row,
                if rows[row] & (1 << col) != 0 {
                    block_tile(design)
                } else {
                    b' '
                },
            );
        }
    }
}

fn draw_start(game: &Game) {
    text(10, 2, b"Press Start");
    text(10, 5, b"High:");
    number(16, 5, game.high_score.score, 5);
    text(10, 6, b"Level:");
    number(16, 6, game.high_score.level as u16, 4);
    text(
        10,
        9,
        if game.menu_item == MenuItem::Random {
            b"> "
        } else {
            b"  "
        },
    );
    text(12, 9, b"RNG: ");
    text(
        17,
        9,
        match game.settings.random_mode {
            RandomMode::Random => b"Random",
            RandomMode::Fair => b"Fair  ",
            RandomMode::Bad => b"Bad   ",
        },
    );
    text(
        10,
        11,
        if game.menu_item == MenuItem::Level {
            b"> "
        } else {
            b"  "
        },
    );
    text(12, 11, b"Level:");
    number(19, 11, game.settings.start_level as u16, 3);
    text(
        10,
        13,
        if game.menu_item == MenuItem::Speed {
            b"> "
        } else {
            b"  "
        },
    );
    text(12, 13, b"Speed:");
    number(19, 13, game.settings.speed as u16, 3);
}

fn draw_game(game: &Game) {
    let message = if game.is_game_over {
        b" Game Over "
    } else if game.is_paused {
        b"  Paused   "
    } else {
        b"           "
    };
    text(10, 2, message);
    text(0, 1, b"Score:");
    number(7, 1, game.score, 5);
    text(21, 1, b"Level:");
    number(27, 1, game.level as u16, 3);
    text(21, 2, b"Lines:");
    number(27, 2, game.lines, 5);

    for x in 0..12 {
        put(
            9 + x,
            4,
            if x == 0 {
                TILE_TOP_LEFT
            } else if x == 11 {
                TILE_TOP_RIGHT
            } else {
                TILE_TOP
            },
        );
        put(
            9 + x,
            28,
            if x == 0 {
                TILE_BOTTOM_LEFT
            } else if x == 11 {
                TILE_BOTTOM_RIGHT
            } else {
                TILE_BOTTOM
            },
        );
    }
    for y in 5..28 {
        put(9, y, TILE_LEFT);
        put(20, y, TILE_RIGHT);
    }

    for y in 0..VISIBLE_ROWS {
        for x in 0..WIDTH {
            let field_y = y + (HEIGHT - VISIBLE_ROWS);
            let mut design = game.field[field_y][x];
            let piece_row = field_y as i16 - game.piece.y as i16;
            let piece_col = x as i16 - game.piece.x as i16;
            if piece_row >= 0
                && piece_row < 4
                && piece_col >= 0
                && piece_col < 4
                && game.piece.shape[piece_row as usize] & (1 << piece_col as usize) != 0
            {
                design = game.piece.design;
            }
            put(10 + x, 5 + y, block_tile(design));
        }
    }

    draw_piece(25, 7, game.next_piece, Game::shape_design(game.next_piece));
    for shape in 0..7u8 {
        let (rows, design) = (Game::shape_tiles(shape), Game::shape_design(shape));
        let top = 6 + shape as usize * 3;
        for row in 0..4 {
            for col in 0..4 {
                put(
                    1 + col,
                    top + row,
                    if rows[row] & (1 << col) != 0 {
                        block_tile(design)
                    } else {
                        b' '
                    },
                );
            }
        }
        number(6, top, game.spawned[shape as usize].min(99), 2);
    }
}

fn render(game: &Game) {
    unsafe { write_bytes(addr_of_mut!(SCREEN).cast::<u8>(), b' ', SCREEN_SIZE) };
    if game.spawned.iter().all(|count| *count == 0) && !game.is_game_over {
        draw_start(game);
    } else {
        draw_game(game);
    }
}

fn flush_screen() -> bool {
    let mut updated = 0usize;
    let mut runs = 0usize;
    let mut index = 0usize;
    unsafe {
        while index < SCREEN_SIZE && updated < MAX_TILES_PER_VBLANK && runs < MAX_RUNS_PER_VBLANK {
            if SCREEN[index] == LAST_SCREEN[index] {
                index += 1;
                continue;
            }
            let start = index;
            let row_end = ((index / 32) + 1) * 32;
            while index < row_end
                && updated < MAX_TILES_PER_VBLANK
                && index - start < MAX_TILES_PER_RUN
                && SCREEN[index] != LAST_SCREEN[index]
            {
                index += 1;
                updated += 1;
            }
            set_ppu_addr(0x2000 + start as u16);
            for tile in start..index {
                write_volatile(PPUDATA, SCREEN[tile]);
                LAST_SCREEN[tile] = SCREEN[tile];
            }
            runs += 1;
        }
    }
    unsafe {
        read_volatile(PPUSTATUS);
        write_volatile(PPUSCROLL, 0);
        write_volatile(PPUSCROLL, 0);
    }
    unsafe {
        for tile in 0..SCREEN_SIZE {
            if SCREEN[tile] != LAST_SCREEN[tile] {
                return false;
            }
        }
    }
    true
}

fn apply_level_palette(level: u8) {
    let (color2, color3) = BLOCK_SCHEMES[level as usize % BLOCK_SCHEMES.len()];
    set_ppu_addr(0x3f06);
    unsafe {
        write_volatile(PPUDATA, color2);
        write_volatile(PPUDATA, color3);
    }
}

#[no_mangle]
pub extern "C" fn main() -> i32 {
    unsafe {
        write_volatile(PPUCTRL, 0);
        write_volatile(PPUMASK, 0);
    }
    wait_vblank();
    wait_vblank();
    write_palette();
    clear_nametable();
    setup_start_attributes();
    unsafe {
        write_bytes(addr_of_mut!(SCREEN).cast::<u8>(), b' ', SCREEN_SIZE);
        write_bytes(addr_of_mut!(LAST_SCREEN).cast::<u8>(), 0xff, SCREEN_SIZE);
    }

    let game_ptr = addr_of_mut!(GAME).cast::<Game>();
    unsafe { game_ptr.write(Game::new(load_high_score())) };
    render(unsafe { &*game_ptr });
    paint_screen();
    unsafe {
        read_volatile(PPUSTATUS);
        write_volatile(PPUSCROLL, 0);
        write_volatile(PPUSCROLL, 0);
        write_volatile(PPUMASK, 0x0a);
    }

    let mut frame = 0u16;
    let mut previous_level = u8::MAX;
    let mut was_in_game = false;
    loop {
        let game = unsafe { &mut *game_ptr };
        let pad = read_controller();
        game.update(pad, frame);
        let is_in_game = game.spawned.iter().any(|count| *count != 0);
        let started_game = is_in_game && !was_in_game;
        let saved_high_score = load_high_score();
        if game.high_score.score != saved_high_score.score
            || game.high_score.level != saved_high_score.level
        {
            save_high_score(game.high_score);
        }
        render(&game);
        wait_vblank();
        if started_game {
            setup_game_attributes();
            unsafe { write_bytes(addr_of_mut!(LAST_SCREEN).cast::<u8>(), 0xff, SCREEN_SIZE) };
            loop {
                wait_vblank();
                if flush_screen() {
                    break;
                }
            }
            game.finish_first_paint();
        }
        if game.spawned.iter().any(|count| *count != 0) && game.level != previous_level {
            apply_level_palette(game.level);
            previous_level = game.level;
        }
        was_in_game = is_in_game;
        if flush_screen() {
            game.finish_first_paint();
        }
        frame = frame.wrapping_add(1);
    }
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    loop {}
}
