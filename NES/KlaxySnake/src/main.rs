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
const ASCII_ZERO: u8 = b'0';
const ASCII_NINE: u8 = b'9';
const SCREEN_WIDTH: u8 = 32;
const SCREEN_HEIGHT: u8 = 28;

#[derive(Default, Clone, Copy)]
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

    fn blank() -> Self {
        Self(b' ')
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

const RING_BUFFER_CAPACITY: usize = 200;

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

    fn try_push(&mut self, value: T) -> bool {
        let next_head = (self.head + 1) % RING_BUFFER_CAPACITY;
        if next_head == self.tail {
            // Buffer is full, cannot push
            return false;
        }
        self.buffer[self.head] = value;
        self.head = next_head;
        true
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

    fn is_empty(&self) -> bool {
        self.head == self.tail
    }
}

#[derive(Copy, Clone, PartialEq)]
enum Direction {
    Up,
    Left,
    Down,
    Right,
}

impl Direction {
    fn opposite(&self) -> Self {
        match self {
            Self::Up => Self::Down,
            Self::Down => Self::Up,
            Self::Left => Self::Right,
            Self::Right => Self::Left,
        }
    }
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

#[derive(Copy, Clone)]
enum WorldChange {
    MoveHead {
        from: WorldCoordinates,
        to: WorldCoordinates,
        added_tail: Option<WorldCoordinates>,
        removed_tail: Option<WorldCoordinates>,
        is_dead: bool,
    },
    RespawnFood {
        from: WorldCoordinates,
        to: WorldCoordinates,
    },
}

#[derive(Copy, Clone)]
enum WorldChanges {
    None,
    One(WorldChange),
    Two(WorldChange, WorldChange),
}

impl WorldChanges {
    fn from_options(opt1: Option<WorldChange>, opt2: Option<WorldChange>) -> Self {
        match (opt1, opt2) {
            (None, None) => Self::None,
            (Some(c), None) | (None, Some(c)) => Self::One(c),
            (Some(c1), Some(c2)) => Self::Two(c1, c2),
        }
    }
}

impl Iterator for WorldChanges {
    type Item = WorldChange;

    fn next(&mut self) -> Option<Self::Item> {
        match self {
            Self::None => None,
            Self::One(c) => {
                let change = *c;
                *self = Self::None;
                Some(change)
            }
            Self::Two(c1, c2) => {
                let change = *c1;
                *self = Self::One(*c2);
                Some(change)
            }
        }
    }
}

struct Snake {
    head: WorldCoordinates,
    tail: RingBuffer<WorldCoordinates>,
    direction: Direction,
    last_step: Direction,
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
            last_step: direction,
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
        if !self.tail.is_empty() && direction == self.last_step.opposite() {
            return;
        }
        self.direction = direction;
    }

    fn collides_with(&self, coord: WorldCoordinates) -> bool {
        self.head == coord || self.tail.iter().any(|c| c == coord)
    }

    fn tick(&mut self, world_size: &WorldCoordinates) -> Option<WorldChange> {
        if self.is_dead {
            return None;
        }
        let is_moving = self.until_next_step.is_zero();
        if is_moving {
            self.until_next_step = Self::step_interval();
            let had_tail = !self.tail.is_empty();
            let new_tail = self.head;
            if !self.tail.try_push(new_tail) {
                todo!()
            }
            let is_growing = self.is_growing;
            let removed_tail = if self.is_growing {
                self.is_growing = false;
                None
            } else {
                self.tail.pop()
            };
            let previous_head_position = self.head;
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
            self.last_step = self.direction;
            if self.tail.iter().any(|c| c == self.head) {
                self.is_dead = true;
            }
            return Some(WorldChange::MoveHead {
                from: previous_head_position,
                to: self.head,
                added_tail: if had_tail || is_growing {
                    Some(new_tail)
                } else {
                    None
                },
                removed_tail,
                is_dead: self.is_dead,
            });
        }
        self.until_next_step.decrement();
        None
    }

    fn grow_on_next_step(&mut self) {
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
    pub fn new(size: WorldCoordinates, rng: &mut RandomNumberGenerator) -> Self {
        let snake = Self::generate_snake(size);
        let mut world = Self {
            size,
            snake,
            food: WorldCoordinates { row: 0, column: 0 },
        };
        world.respawn_food(rng);
        world
    }

    pub fn tick(&mut self, rng: &mut RandomNumberGenerator) -> WorldChanges {
        let snake_change = self.snake.tick(&self.size);
        let food_change = if self.snake.head() == self.food {
            self.snake.grow_on_next_step();
            Some(self.respawn_food(rng))
        } else {
            None
        };
        WorldChanges::from_options(food_change, snake_change)
    }

    fn respawn_food(&mut self, rng: &mut RandomNumberGenerator) -> WorldChange {
        loop {
            let candidate = WorldCoordinates {
                row: rng.next_u8(self.size.row - 1) as u8,
                column: rng.next_u8(self.size.column - 1) as u8,
            };
            if !self.snake.collides_with(candidate) {
                let old_position = self.food;
                self.food = candidate;
                break WorldChange::RespawnFood {
                    from: old_position,
                    to: candidate,
                };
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

    fn reset_if_dead(&mut self, rng: &mut RandomNumberGenerator) -> bool {
        if self.snake.is_dead {
            self.snake = Self::generate_snake(self.size);
            self.respawn_food(rng);
            true
        } else {
            false
        }
    }
}

fn world_to_screen_buffer_coordinates(world: WorldCoordinates) -> ScreenBufferCoordinates {
    let offset = ScreenBufferCoordinates::new(1, 0);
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

const MAX_TILE_UPDATES: usize = 8;
const MAX_SCREEN_CHANGES: usize = 6;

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

    fn has_space(&self) -> bool {
        self.count < MAX_SCREEN_CHANGES
    }

    fn set_tile(&mut self, coordinates: ScreenBufferCoordinates, tile: TileIndex) {
        assert!(self.has_space());
        self.tiles[self.count] = TileUpdate { coordinates, tile };
        self.count += 1;
    }

    fn render(&mut self, input: &mut Input) {
        if self.count == 0 {
            wait_vblank(input);
        } else {
            // Limit PPU writes to the time available during vertical blank.
            for batch in self.tiles[..self.count].chunks(MAX_TILE_UPDATES) {
                wait_vblank(input);
                write_screen_buffer_updates(batch);
                reset_scroll();
            }
            self.count = 0;
        }
    }
}

fn translate_initial_state_to_screen_changes(world: &World, screen_changes: &mut ScreenChanges) {
    screen_changes.set_tile(
        world_to_screen_buffer_coordinates(world.food),
        TileIndex::food(),
    );
    screen_changes.set_tile(
        world_to_screen_buffer_coordinates(world.snake.head),
        TileIndex::head(),
    );
}

fn translate_world_changes_to_screen_changes(
    mut world_changes: WorldChanges,
    screen_changes: &mut ScreenChanges,
) {
    for change in world_changes {
        match change {
            WorldChange::MoveHead {
                from,
                to,
                added_tail,
                removed_tail,
                is_dead,
            } => {
                if let Some(removed_tail) = removed_tail {
                    screen_changes.set_tile(
                        world_to_screen_buffer_coordinates(removed_tail),
                        TileIndex::blank(),
                    );
                }
                if let Some(added_tail) = added_tail {
                    screen_changes.set_tile(
                        world_to_screen_buffer_coordinates(added_tail),
                        TileIndex::tail(),
                    );
                } else {
                    screen_changes
                        .set_tile(world_to_screen_buffer_coordinates(from), TileIndex::blank());
                }
                screen_changes.set_tile(world_to_screen_buffer_coordinates(to), TileIndex::head());
            }
            WorldChange::RespawnFood { from, to } => {
                screen_changes
                    .set_tile(world_to_screen_buffer_coordinates(from), TileIndex::blank());
                screen_changes.set_tile(world_to_screen_buffer_coordinates(to), TileIndex::food());
            }
        }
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

enum PlayerAction {
    Turn(Direction),
    Reset,
}

struct Controls {
    previous_direction: Option<Direction>,
}

impl Controls {
    fn new() -> Self {
        Self {
            previous_direction: None,
        }
    }

    fn process_input(&mut self, input: &Input) -> Option<PlayerAction> {
        if input.start {
            return Some(PlayerAction::Reset);
        }
        self.previous_direction = Self::find_new_direction(self.previous_direction, input);
        self.previous_direction.map(PlayerAction::Turn)
    }

    fn find_new_direction(
        previous_direction: Option<Direction>,
        input: &Input,
    ) -> Option<Direction> {
        if let Some(direction) = previous_direction {
            let mut new_input = *input;
            match direction {
                Direction::Up => new_input.up = false,
                Direction::Down => new_input.down = false,
                Direction::Left => new_input.left = false,
                Direction::Right => new_input.right = false,
            }
            let direction_change = Self::input_to_direction(&new_input);
            if direction_change.is_some() {
                return direction_change;
            }
        }
        Self::input_to_direction(input)
    }

    fn input_to_direction(input: &Input) -> Option<Direction> {
        if input.up {
            Some(Direction::Up)
        } else if input.down {
            Some(Direction::Down)
        } else if input.left {
            Some(Direction::Left)
        } else if input.right {
            Some(Direction::Right)
        } else {
            None
        }
    }
}

enum InputOutcome {
    Continue,
    Reset,
}

fn handle_input(
    controls: &mut Controls,
    world: &mut World,
    input: &Input,
    rng: &mut RandomNumberGenerator,
) -> InputOutcome {
    let action = controls.process_input(input);
    if let Some(action) = action {
        match action {
            PlayerAction::Turn(direction) => world.snake.set_direction(direction),
            PlayerAction::Reset => {
                if world.reset_if_dead(rng) {
                    return InputOutcome::Reset;
                }
            }
        }
    }
    InputOutcome::Continue
}

fn clear_screen(changes: &mut ScreenChanges) {
    let mut ignored_input = Input::default();
    for row in 0..SCREEN_HEIGHT {
        for column in 0..SCREEN_WIDTH {
            if (!changes.has_space()) {
                changes.render(&mut ignored_input);
                assert!(changes.has_space());
            }
            changes.set_tile(ScreenBufferCoordinates { row, column }, TileIndex::blank());
        }
    }
    changes.render(&mut ignored_input);
}

fn process_io(
    controls: &mut Controls,
    input: &mut Input,
    world: &mut World,
    rng: &mut RandomNumberGenerator,
    changes: &mut ScreenChanges,
) {
    changes.render(input);
    if let InputOutcome::Reset = handle_input(controls, world, &input, rng) {
        clear_screen(changes);
        translate_initial_state_to_screen_changes(world, changes);
    }
}

#[no_mangle]
pub extern "C" fn main() -> i32 {
    disable_rendering();
    let mut controls = Controls::new();
    let mut input = Input::default();
    wait_vblank(&mut input);
    write_palette();
    clear_nametable();
    reset_scroll();
    unsafe { write_volatile(PPU_MASK, PPU_MASK_SHOW_BACKGROUND) };

    let mut rng = RandomNumberGenerator::new(12345);
    let mut world = World::new(
        WorldCoordinates {
            row: SCREEN_HEIGHT,
            column: SCREEN_WIDTH,
        },
        &mut rng,
    );
    let mut changes = ScreenChanges::new();
    translate_initial_state_to_screen_changes(&world, &mut changes);
    process_io(
        &mut controls,
        &mut input,
        &mut world,
        &mut rng,
        &mut changes,
    );

    loop {
        let world_changes = world.tick(&mut rng);
        translate_world_changes_to_screen_changes(world_changes, &mut changes);
        process_io(
            &mut controls,
            &mut input,
            &mut world,
            &mut rng,
            &mut changes,
        );
    }
}

#[panic_handler]
fn panic(info: &PanicInfo) -> ! {
    loop {}
}
