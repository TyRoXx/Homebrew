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
const FRAME_COUNT_ROW: u8 = 1;
const FRAME_COUNT_COLUMN: u8 = 0;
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

struct RandomNumberGenerator {
    state: u32,
}

impl RandomNumberGenerator {
    fn new(seed: u32) -> Self {
        Self { state: seed }
    }

    fn next_u8(&mut self, max: u8) -> u8 {
        // AI generated pseudorandom number generation using a linear congruential generator.
        self.state = self.state.wrapping_mul(1664525).wrapping_add(1013904223);
        (self.state % (max + 1) as u32) as u8
    }
}

#[derive(Copy, Clone)]
struct TileIndex(u8);

impl TileIndex {
    fn head() -> Self {
        Self(b'S')
    }

    fn tail() -> Self {
        Self(b'T')
    }

    fn food() -> Self {
        Self(b'F')
    }
}

#[derive(Copy, Clone, PartialEq, Default)]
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

fn write_snake_head(head: TileCoordinates) {
    write_tiles(head, core::iter::once(TileIndex::head()));
}

fn write_snake_tail<I: Iterator<Item = TileCoordinates>>(tail: I) {
    for coord in tail {
        write_tiles(coord, core::iter::once(TileIndex::tail()));
    }
}

fn write_food(coords: TileCoordinates) {
    write_tiles(coords, core::iter::once(TileIndex::food()));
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

struct Time {
    ticks: u16,
}

impl Time {
    fn new(ticks: u16) -> Self {
        Self { ticks }
    }

    fn is_zero(&self) -> bool {
        self.ticks == 0
    }

    fn decrement(&mut self) {
        assert!(self.ticks > 0);
        self.ticks -= 1;
    }
}

struct RingBuffer<T> {
    buffer: [T; 8],
    head: usize,
    tail: usize,
}

impl<T: Copy + Default> RingBuffer<T> {
    fn new() -> Self {
        Self {
            buffer: [T::default(); 8],
            head: 0,
            tail: 0,
        }
    }

    fn push(&mut self, value: T) {
        self.buffer[self.head] = value;
        self.head = (self.head + 1) % 8;
        if self.head == self.tail {
            self.tail = (self.tail + 1) % 8;
        }
    }

    fn pop(&mut self) -> Option<T> {
        if self.head == self.tail {
            None
        } else {
            let value = self.buffer[self.tail];
            self.tail = (self.tail + 1) % 8;
            Some(value)
        }
    }

    fn iter(&self) -> impl Iterator<Item = T> + '_ {
        let mut index = self.tail;
        let count = if self.head >= self.tail {
            self.head - self.tail
        } else {
            8 - self.tail + self.head
        };
        (0..count).map(move |i| {
            let value = self.buffer[index];
            index = (index + 1) % 8;
            value
        })
    }
}

enum Direction {
    Up,
    Left,
    Down,
    Right,
}

#[derive(Copy, Clone, PartialEq, Default)]
struct WorldCoordinates {
    row: u8,
    column: u8,
}

impl WorldCoordinates {
    fn new(row: u8, column: u8) -> Self {
        Self { row, column }
    }
}

struct Snake {
    head: WorldCoordinates,
    tail: RingBuffer<WorldCoordinates>,
    direction: Direction,
    until_next_step: Time,
    is_growing: bool,
}

impl Snake {
    fn new(head: WorldCoordinates, direction: Direction) -> Self {
        Self {
            head,
            tail: RingBuffer::new(),
            direction,
            until_next_step: Self::step_interval(),
            is_growing: false,
        }
    }

    fn head(&self) -> WorldCoordinates {
        self.head
    }

    fn tail(&self) -> &RingBuffer<WorldCoordinates> {
        &self.tail
    }

    fn tick(&mut self) {
        if self.until_next_step.is_zero() {
            self.until_next_step = Self::step_interval();
            self.tail.push(self.head);
            if self.is_growing {
                self.is_growing = false;
            } else {
                self.tail.pop();
            }
            match self.direction {
                Direction::Up => self.head.row -= 1,
                Direction::Left => self.head.column -= 1,
                Direction::Down => self.head.row += 1,
                Direction::Right => self.head.column += 1,
            }
        }
        self.until_next_step.decrement();
    }

    fn grow(&mut self) {
        self.is_growing = true;
    }

    fn step_interval() -> Time {
        Time::new(60)
    }
}

struct World {
    size: WorldCoordinates,
    snake: Snake,
    food: WorldCoordinates,
}

impl World {
    fn new(size: WorldCoordinates, snake: Snake, food: WorldCoordinates) -> Self {
        Self { size, snake, food }
    }

    fn tick(&mut self, rng: &mut RandomNumberGenerator) {
        self.snake.tick();
        if self.snake.head() == self.food {
            self.snake.grow();
            self.food = WorldCoordinates {
                row: rng.next_u8(self.size.row - 1) as u8,
                column: rng.next_u8(self.size.column - 1) as u8,
            };
        }
    }
}

fn world_to_tile_coordinates(world: WorldCoordinates) -> TileCoordinates {
    let offset = TileCoordinates::new(2, 0);
    TileCoordinates::new(world.row + offset.row, world.column + offset.column)
}

fn render_world(world: &World) {
    write_snake_head(world_to_tile_coordinates(world.snake.head()));
    write_snake_tail(
        world
            .snake
            .tail()
            .iter()
            .map(|wc| world_to_tile_coordinates(wc)),
    );
    write_food(world_to_tile_coordinates(world.food));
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

    let mut rng = RandomNumberGenerator::new(12345);
    let mut world = World::new(
        WorldCoordinates {
            row: 31,
            column: 30,
        },
        Snake::new(WorldCoordinates { row: 3, column: 2 }, Direction::Right),
        WorldCoordinates { row: 3, column: 7 },
    );

    loop {
        increment_frame_count(&mut frame_count);
        world.tick(&mut rng);
        wait_vblank();
        render_world(&world);
        write_frame_count(&frame_count);
        reset_scroll();
    }
}

#[panic_handler]
fn panic(_: &PanicInfo) -> ! {
    loop {}
}
