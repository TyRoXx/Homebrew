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

const CONTROLLER_PORT_1: *mut u8 = 0x4016 as *mut u8;
const CONTROLLER_STROBE_ON: u8 = 1;
const CONTROLLER_STROBE_OFF: u8 = 0;
const CONTROLLER_BUTTON_PRESSED: u8 = 1;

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
const FRAME_COUNT_DIGITS: usize = 5;
const ASCII_ZERO: u8 = b'0';
const ASCII_NINE: u8 = b'9';
const SCREEN_WIDTH: u8 = 32;
const SCREEN_HEIGHT: u8 = 30;

#[derive(Default)]
struct Input {
    pub up: bool,
    pub left: bool,
    pub down: bool,
    pub right: bool,
    pub start: bool,
}

fn wait_vblank(input: &mut Input) {
    // I/O: poll PPU_STATUS until the vertical blank flag is set.
    unsafe { while read_volatile(PPU_STATUS) & PPU_STATUS_VBLANK == PPU_STATUS_NOT_IN_VBLANK {} }

    // I/O: latch controller state, then read A, B, Select, Start, Up, Down, Left, Right.
    unsafe {
        write_volatile(CONTROLLER_PORT_1, CONTROLLER_STROBE_ON);
        write_volatile(CONTROLLER_PORT_1, CONTROLLER_STROBE_OFF);

        let _ = read_volatile(CONTROLLER_PORT_1);
        let _ = read_volatile(CONTROLLER_PORT_1);
        let _ = read_volatile(CONTROLLER_PORT_1);
        input.start = read_volatile(CONTROLLER_PORT_1) & CONTROLLER_BUTTON_PRESSED != 0;
        input.up = read_volatile(CONTROLLER_PORT_1) & CONTROLLER_BUTTON_PRESSED != 0;
        input.down = read_volatile(CONTROLLER_PORT_1) & CONTROLLER_BUTTON_PRESSED != 0;
        input.left = read_volatile(CONTROLLER_PORT_1) & CONTROLLER_BUTTON_PRESSED != 0;
        input.right = read_volatile(CONTROLLER_PORT_1) & CONTROLLER_BUTTON_PRESSED != 0;
    }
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

#[derive(Copy, Clone, PartialEq)]
struct TileIndex(u8);

impl TileIndex {
    fn head() -> Self {
        Self(b'H')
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

const RING_BUFFER_CAPACITY: usize = 27;

struct RingBuffer<T> {
    buffer: [T; RING_BUFFER_CAPACITY],
    head: usize,
    tail: usize,
}

impl<T: Copy + Default> RingBuffer<T> {
    fn new() -> Self {
        Self {
            buffer: [T::default(); RING_BUFFER_CAPACITY],
            head: 0,
            tail: 0,
        }
    }

    fn push(&mut self, value: T) {
        self.buffer[self.head] = value;
        self.head = (self.head + 1) % RING_BUFFER_CAPACITY;
        if self.head == self.tail {
            self.tail = (self.tail + 1) % RING_BUFFER_CAPACITY;
        }
    }

    fn pop(&mut self) -> Option<T> {
        if self.head == self.tail {
            None
        } else {
            let value = self.buffer[self.tail];
            self.tail = (self.tail + 1) % RING_BUFFER_CAPACITY;
            Some(value)
        }
    }

    fn iter(&self) -> impl Iterator<Item = T> + '_ {
        let mut index = self.tail;
        let count = if self.head >= self.tail {
            self.head - self.tail
        } else {
            RING_BUFFER_CAPACITY - self.tail + self.head
        };
        (0..count).map(move |i| {
            let value = self.buffer[index];
            index = (index + 1) % RING_BUFFER_CAPACITY;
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
    is_dead: bool,
}

impl Snake {
    fn new(head: WorldCoordinates, direction: Direction) -> Self {
        Self {
            head,
            tail: RingBuffer::new(),
            direction,
            until_next_step: Self::step_interval(),
            is_growing: false,
            is_dead: false,
        }
    }

    fn head(&self) -> WorldCoordinates {
        self.head
    }

    fn tail(&self) -> &RingBuffer<WorldCoordinates> {
        &self.tail
    }

    fn set_direction(&mut self, direction: Direction) {
        self.direction = direction;
    }

    fn collides_with(&self, coord: WorldCoordinates) -> bool {
        self.head == coord || self.tail.iter().any(|c| c == coord)
    }

    fn tick(&mut self, world_size: &WorldCoordinates) {
        if self.is_dead {
            return;
        }
        if self.until_next_step.is_zero() {
            self.until_next_step = Self::step_interval();
            self.tail.push(self.head);
            if self.is_growing {
                self.is_growing = false;
            } else {
                self.tail.pop();
            }
            match self.direction {
                Direction::Up => {
                    if self.head.row == 0 {
                        self.head.row = world_size.row - 1
                    } else {
                        self.head.row -= 1
                    }
                }
                Direction::Left => {
                    if self.head.column == 0 {
                        self.head.column = world_size.column - 1
                    } else {
                        self.head.column -= 1
                    }
                }
                Direction::Down => {
                    if self.head.row == world_size.row - 1 {
                        self.head.row = 0
                    } else {
                        self.head.row += 1
                    }
                }
                Direction::Right => {
                    if self.head.column == world_size.column - 1 {
                        self.head.column = 0
                    } else {
                        self.head.column += 1
                    }
                }
            }
            if self.tail.iter().any(|c| c == self.head) {
                self.is_dead = true;
            }
        }
        self.until_next_step.decrement();
    }

    fn grow(&mut self) {
        self.is_growing = true;
    }

    fn step_interval() -> Time {
        Time::new(10)
    }
}

struct World {
    size: WorldCoordinates,
    snake: Snake,
    food: WorldCoordinates,
}

impl World {
    fn new(size: WorldCoordinates, rng: &mut RandomNumberGenerator) -> Self {
        let snake = Self::generate_snake(size);
        let mut world = Self {
            size,
            snake,
            food: WorldCoordinates { row: 0, column: 0 },
        };
        world.respawn_food(rng);
        world
    }

    fn tick(&mut self, rng: &mut RandomNumberGenerator) {
        self.snake.tick(&self.size);
        if self.snake.head() == self.food {
            self.snake.grow();
            self.respawn_food(rng);
        }
    }

    fn respawn_food(&mut self, rng: &mut RandomNumberGenerator) {
        loop {
            let candidate = WorldCoordinates {
                row: rng.next_u8(self.size.row - 1) as u8,
                column: rng.next_u8(self.size.column - 1) as u8,
            };
            if !self.snake.collides_with(candidate) {
                self.food = candidate;
                break;
            }
        }
    }

    fn generate_snake(world_size: WorldCoordinates) -> Snake {
        Snake::new(
            WorldCoordinates {
                row: world_size.row / 2,
                column: world_size.column / 2,
            },
            Direction::Right,
        )
    }

    fn reset_if_dead(&mut self, rng: &mut RandomNumberGenerator) {
        if self.snake.is_dead {
            self.snake = Self::generate_snake(self.size);
            self.respawn_food(rng);
        }
    }
}

fn world_to_screen_buffer_coordinates(world: WorldCoordinates) -> ScreenBufferCoordinates {
    let offset = ScreenBufferCoordinates::new(2, 0);
    ScreenBufferCoordinates::new(world.row + offset.row, world.column + offset.column)
}

#[derive(Copy, Clone, PartialEq, Default)]
struct ScreenBufferCoordinates {
    row: u8,
    column: u8,
}

impl ScreenBufferCoordinates {
    fn new(row: u8, column: u8) -> Self {
        Self { row, column }
    }
}

struct ScreenBuffer {
    /// in order to save memory, each byte stores two tiles (4 bits per tile)
    tiles: [[u8; SCREEN_WIDTH as usize / 2]; SCREEN_HEIGHT as usize],
}

impl ScreenBuffer {
    fn new() -> Self {
        Self {
            tiles: [[0; SCREEN_WIDTH as usize / 2]; SCREEN_HEIGHT as usize],
        }
    }

    fn write(
        &mut self,
        tile: ScreenBufferCoordinates,
        value: TileIndex,
        changes: &mut ScreenChanges,
    ) {
        if tile.row < SCREEN_HEIGHT && tile.column < SCREEN_WIDTH {
            let compressed = Self::compress_tile_index(value).unwrap();
            let previous = self.read(tile).unwrap();
            if previous == value {
                return;
            }
            changes.record(tile, previous);
            let byte_index = tile.column as usize / 2;
            if tile.column % 2 == 0 {
                self.tiles[tile.row as usize][byte_index] &= 0x0F;
                self.tiles[tile.row as usize][byte_index] |= compressed << 4;
            } else {
                self.tiles[tile.row as usize][byte_index] &= 0xF0;
                self.tiles[tile.row as usize][byte_index] |= compressed & 0x0F;
            }
        }
    }

    fn write_tiles(
        &mut self,
        start: ScreenBufferCoordinates,
        tiles: impl Iterator<Item = TileIndex>,
        changes: &mut ScreenChanges,
    ) {
        let mut current = start;
        for tile in tiles {
            self.write(current, tile, changes);
            current.column += 1;
        }
    }

    fn read(&self, tile: ScreenBufferCoordinates) -> Option<TileIndex> {
        let byte_index = tile.column as usize / 2;
        let compressed = if tile.column % 2 == 0 {
            self.tiles[tile.row as usize][byte_index] >> 4
        } else {
            self.tiles[tile.row as usize][byte_index] & 0x0F
        };
        Self::uncompress_tile_index(compressed)
    }

    fn compress_tile_index(tile: TileIndex) -> Option<u8> {
        match tile.0 {
            b' ' => Some(0),
            b'H' => Some(1),
            b'T' => Some(2),
            b'F' => Some(3),
            b'0' => Some(4),
            b'1' => Some(5),
            b'2' => Some(6),
            b'3' => Some(7),
            b'4' => Some(8),
            b'5' => Some(9),
            b'6' => Some(10),
            b'7' => Some(11),
            b'8' => Some(12),
            b'9' => Some(13),
            _ => None,
        }
    }

    fn uncompress_tile_index(compressed: u8) -> Option<TileIndex> {
        match compressed {
            0 => Some(TileIndex(b' ')),
            1 => Some(TileIndex(b'H')),
            2 => Some(TileIndex(b'T')),
            3 => Some(TileIndex(b'F')),
            4 => Some(TileIndex(b'0')),
            5 => Some(TileIndex(b'1')),
            6 => Some(TileIndex(b'2')),
            7 => Some(TileIndex(b'3')),
            8 => Some(TileIndex(b'4')),
            9 => Some(TileIndex(b'5')),
            10 => Some(TileIndex(b'6')),
            11 => Some(TileIndex(b'7')),
            12 => Some(TileIndex(b'8')),
            13 => Some(TileIndex(b'9')),
            _ => None,
        }
    }
}

fn write_frame_count(
    screen_buffer: &mut ScreenBuffer,
    digits: &[u8; FRAME_COUNT_DIGITS],
    changes: &mut ScreenChanges,
) {
    screen_buffer.write_tiles(
        ScreenBufferCoordinates::new(FRAME_COUNT_ROW, FRAME_COUNT_COLUMN),
        digits.iter().copied().map(TileIndex),
        changes,
    );
}

fn render_world(
    screen_buffer: &mut ScreenBuffer,
    world: &World,
    clear: bool,
    changes: &mut ScreenChanges,
) {
    let blank = TileIndex(BLANK_TILE_INDEX);
    for coord in world.snake.tail().iter() {
        screen_buffer.write(
            world_to_screen_buffer_coordinates(coord),
            if clear { blank } else { TileIndex::tail() },
            changes,
        );
    }
    screen_buffer.write(
        world_to_screen_buffer_coordinates(world.snake.head()),
        if clear { blank } else { TileIndex::head() },
        changes,
    );
    screen_buffer.write(
        world_to_screen_buffer_coordinates(world.food),
        if clear { blank } else { TileIndex::food() },
        changes,
    );
}

const MAX_TILE_UPDATES: usize = 8;
const MAX_SCREEN_CHANGES: usize = FRAME_COUNT_DIGITS + 2 * (RING_BUFFER_CAPACITY + 1);

#[derive(Copy, Clone)]
struct TileUpdate {
    coordinates: ScreenBufferCoordinates,
    tile: TileIndex,
}

struct ScreenChanges {
    tiles: [TileUpdate; MAX_SCREEN_CHANGES],
    count: usize,
}

impl ScreenChanges {
    fn new() -> Self {
        Self {
            tiles: [TileUpdate {
                coordinates: ScreenBufferCoordinates::default(),
                tile: TileIndex(BLANK_TILE_INDEX),
            }; MAX_SCREEN_CHANGES],
            count: 0,
        }
    }

    fn record(&mut self, coordinates: ScreenBufferCoordinates, previous: TileIndex) {
        // Keep the original value when a tile is cleared and redrawn in the same frame.
        if self.tiles[..self.count]
            .iter()
            .any(|change| change.coordinates == coordinates)
        {
            return;
        }
        self.tiles[self.count] = TileUpdate {
            coordinates,
            tile: previous,
        };
        self.count += 1;
    }

    fn prepare_updates(&mut self, screen: &ScreenBuffer) {
        let mut count = 0;
        for index in 0..self.count {
            let change = self.tiles[index];
            let tile = screen.read(change.coordinates).unwrap();
            if tile != change.tile {
                self.tiles[count] = TileUpdate {
                    coordinates: change.coordinates,
                    tile,
                };
                count += 1;
            }
        }
        self.count = count;
    }
}

fn write_screen_buffer_updates(updates: &[TileUpdate]) {
    for update in updates {
        let coordinates = update.coordinates;
        set_ppu_addr(
            NAMETABLE_A_ADDRESS
                + coordinates.row as u16 * NAMETABLE_WIDTH
                + coordinates.column as u16,
        );
        unsafe { write_volatile(PPU_DATA, update.tile.0) };
    }
}

fn handle_input(world: &mut World, input: &Input, rng: &mut RandomNumberGenerator) {
    if input.up {
        world.snake.set_direction(Direction::Up);
    } else if input.down {
        world.snake.set_direction(Direction::Down);
    } else if input.left {
        world.snake.set_direction(Direction::Left);
    } else if input.right {
        world.snake.set_direction(Direction::Right);
    } else if input.start {
        world.reset_if_dead(rng);
    }
}

#[no_mangle]
pub extern "C" fn main() -> i32 {
    disable_rendering();
    let mut input = Input::default();
    wait_vblank(&mut input);
    write_palette();
    clear_nametable();
    let mut frame_count = [ASCII_ZERO; FRAME_COUNT_DIGITS];
    reset_scroll();
    unsafe { write_volatile(PPU_MASK, PPU_MASK_SHOW_BACKGROUND) };

    let mut rng = RandomNumberGenerator::new(12345);
    let mut world = World::new(
        WorldCoordinates {
            row: SCREEN_HEIGHT - 1,
            column: SCREEN_WIDTH,
        },
        &mut rng,
    );
    let mut screen_buffer = ScreenBuffer::new();
    let mut changes = ScreenChanges::new();

    loop {
        changes.count = 0;
        render_world(&mut screen_buffer, &world, true, &mut changes);
        increment_frame_count(&mut frame_count);
        world.tick(&mut rng);
        handle_input(&mut world, &input, &mut rng);
        render_world(&mut screen_buffer, &world, false, &mut changes);
        write_frame_count(&mut screen_buffer, &frame_count, &mut changes);
        changes.prepare_updates(&screen_buffer);
        if changes.count == 0 {
            wait_vblank(&mut input);
        } else {
            // Limit PPU writes to the time available during vertical blank.
            for batch in changes.tiles[..changes.count].chunks(MAX_TILE_UPDATES) {
                wait_vblank(&mut input);
                write_screen_buffer_updates(batch);
                reset_scroll();
            }
        }
    }
}

fn write_line_number(line: u32) {
    let mut digits = [ASCII_ZERO; FRAME_COUNT_DIGITS];
    let mut value = line;
    for digit in digits.iter_mut().rev() {
        *digit = ASCII_ZERO + (value % 10) as u8;
        value /= 10;
    }

    disable_rendering();
    let mut input = Input::default();
    wait_vblank(&mut input);
    clear_nametable();
    write_tiles(
        TileCoordinates::new(SCREEN_HEIGHT - 1, SCREEN_WIDTH - FRAME_COUNT_DIGITS as u8),
        digits.iter().copied().map(TileIndex),
    );
    reset_scroll();
    unsafe { write_volatile(PPU_MASK, PPU_MASK_SHOW_BACKGROUND) };
}

#[panic_handler]
fn panic(info: &PanicInfo) -> ! {
    let line = info.location().map_or(0, |location| location.line());
    write_line_number(line);
    loop {}
}
