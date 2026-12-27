pub const WIDTH: usize = 10;
pub const HEIGHT: usize = 27;
pub const VISIBLE_ROWS: usize = 23;

const SHAPE_COUNT: usize = 7;
const BAG_EVEN_SECTION: usize = SHAPE_COUNT * 3;
const BAG_SIZE: usize = BAG_EVEN_SECTION + 4;
const START_LEVEL_MAX: u8 = 29;
const MANUAL_INTERVAL: u16 = 6;
const FAST_MANUAL_INTERVAL: u16 = 4;

pub const PAD_A: u8 = 0x01;
pub const PAD_B: u8 = 0x02;
pub const PAD_SELECT: u8 = 0x04;
pub const PAD_START: u8 = 0x08;
pub const PAD_UP: u8 = 0x10;
pub const PAD_DOWN: u8 = 0x20;
pub const PAD_LEFT: u8 = 0x40;
pub const PAD_RIGHT: u8 = 0x80;

const SHAPES: [[u8; 4]; SHAPE_COUNT] = [
    [0b0011, 0b0011, 0, 0],
    [0b1111, 0, 0, 0],
    [0b0010, 0b0111, 0, 0],
    [0b0100, 0b0111, 0, 0],
    [0b0001, 0b0111, 0, 0],
    [0b0110, 0b0011, 0, 0],
    [0b0011, 0b0110, 0, 0],
];

const DESIGNS: [u8; SHAPE_COUNT] = [1, 2, 3, 2, 1, 2, 3];
const KICKS: [(i8, i8); 17] = [
    (0, 0),
    (-1, 0),
    (1, 0),
    (-2, 0),
    (2, 0),
    (0, -1),
    (0, 1),
    (-1, -1),
    (1, -1),
    (-1, 1),
    (1, 1),
    (0, -2),
    (0, 2),
    (-1, -2),
    (1, -2),
    (-1, 2),
    (1, 2),
];

#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum RandomMode {
    Random = 0,
    Fair = 1,
    Bad = 2,
}

#[derive(Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum MenuItem {
    Random = 0,
    Level = 1,
    Speed = 2,
}

#[derive(Clone, Copy)]
pub struct Settings {
    pub random_mode: RandomMode,
    pub start_level: u8,
    pub speed: u8,
}

impl Default for Settings {
    fn default() -> Self {
        Self {
            random_mode: RandomMode::Random,
            start_level: 0,
            speed: 0,
        }
    }
}

#[derive(Clone, Copy, Default)]
pub struct HighScore {
    pub score: u16,
    pub level: u8,
}

#[derive(Clone, Copy, Default)]
pub struct Piece {
    pub x: i8,
    pub y: i8,
    pub shape: [u8; 4],
    pub design: u8,
}

pub struct Game {
    pub field: [[u8; WIDTH]; HEIGHT],
    pub piece: Piece,
    pub next_piece: u8,
    pub score: u16,
    pub lines: u16,
    pub level: u8,
    pub spawned: [u16; SHAPE_COUNT],
    pub is_game_over: bool,
    pub is_paused: bool,
    pub settings: Settings,
    pub menu_item: MenuItem,
    pub high_score: HighScore,
    rng: u32,
    has_seeded_rng: bool,
    bag: [u8; BAG_SIZE],
    bag_index: usize,
    next_auto_fall: u16,
    next_manual_move: u16,
    manual_duration: u8,
    push_down_distance: u8,
    pieces_on_level: u16,
    moving_manually: bool,
    rotate_left_down: bool,
    rotate_right_down: bool,
    was_start_down: bool,
    was_select_down: bool,
    was_up_down: bool,
    was_down_down: bool,
    was_left_down: bool,
    was_right_down: bool,
    first_paint: bool,
}

impl Game {
    pub fn new(high_score: HighScore) -> Self {
        Self {
            field: [[0; WIDTH]; HEIGHT],
            piece: Piece::default(),
            next_piece: 0,
            score: 0,
            lines: 0,
            level: 0,
            spawned: [0; SHAPE_COUNT],
            is_game_over: false,
            is_paused: false,
            settings: Settings::default(),
            menu_item: MenuItem::Random,
            high_score,
            rng: 0,
            has_seeded_rng: false,
            bag: [0; BAG_SIZE],
            bag_index: BAG_SIZE,
            next_auto_fall: 0,
            next_manual_move: MANUAL_INTERVAL,
            manual_duration: 0,
            push_down_distance: 0,
            pieces_on_level: 0,
            moving_manually: false,
            rotate_left_down: false,
            rotate_right_down: false,
            was_start_down: false,
            was_select_down: false,
            was_up_down: false,
            was_down_down: false,
            was_left_down: false,
            was_right_down: false,
            first_paint: true,
        }
    }

    pub fn shape_tiles(shape: u8) -> [u8; 4] {
        SHAPES[shape as usize]
    }

    pub fn shape_design(shape: u8) -> u8 {
        DESIGNS[shape as usize]
    }

    pub fn start(&mut self, frame: u16) {
        if !self.has_seeded_rng {
            self.rng = 0x9e37_79b9 ^ frame as u32;
            self.has_seeded_rng = true;
        }
        self.field = [[0; WIDTH]; HEIGHT];
        self.score = 0;
        self.lines = 0;
        self.level = self.settings.start_level;
        self.spawned = [0; SHAPE_COUNT];
        self.is_game_over = false;
        self.is_paused = false;
        self.pieces_on_level = 0;
        self.push_down_distance = 0;
        self.next_auto_fall = 0;
        self.next_manual_move = MANUAL_INTERVAL;
        self.manual_duration = 0;
        self.moving_manually = false;
        self.rotate_left_down = false;
        self.rotate_right_down = false;
        self.was_up_down = false;
        self.was_down_down = false;
        self.was_left_down = false;
        self.was_right_down = false;
        self.first_paint = true;
        self.bag_index = BAG_SIZE;
        self.next_piece = self.peek_next_piece();
        self.pop_piece();
        self.spawn_piece();
    }

    pub fn update(&mut self, pad: u8, frame: u16) {
        let start_down = pad & PAD_START != 0;
        let select_down = pad & PAD_SELECT != 0;
        let start_pressed = start_down && !self.was_start_down;
        let select_pressed = select_down && !self.was_select_down;
        self.was_start_down = start_down;
        self.was_select_down = select_down;

        if self.is_game_over {
            if start_pressed || pad & PAD_A != 0 {
                self.start(frame);
            }
            return;
        }

        if self.spawned == [0; SHAPE_COUNT] {
            if select_pressed {
                self.settings.random_mode = match self.settings.random_mode {
                    RandomMode::Random => RandomMode::Fair,
                    RandomMode::Fair => RandomMode::Bad,
                    RandomMode::Bad => RandomMode::Random,
                };
            }
            self.update_menu(pad, start_pressed, frame);
            return;
        }

        if self.is_paused {
            if start_pressed {
                self.is_paused = false;
            }
            return;
        }
        if start_pressed {
            self.is_paused = true;
            return;
        }

        let delta = if self.first_paint { 0 } else { 1 };
        self.next_auto_fall = self.next_auto_fall.wrapping_add(delta);
        if self.moving_manually {
            self.next_manual_move = self.next_manual_move.wrapping_add(delta);
        }

        if pad & (PAD_DOWN | PAD_LEFT | PAD_RIGHT) != 0 {
            if !self.moving_manually {
                self.moving_manually = true;
            }
            let interval = if self.manual_duration >= (MANUAL_INTERVAL * 3) as u8 {
                FAST_MANUAL_INTERVAL
            } else {
                MANUAL_INTERVAL
            };
            if self.next_manual_move >= interval {
                if pad & PAD_DOWN != 0 {
                    if pad & (PAD_LEFT | PAD_RIGHT) != 0 {
                        if self.try_move(0, 1) {
                            self.push_down_distance = self.push_down_distance.wrapping_add(1);
                        }
                    } else if self.fall_one_line() {
                        self.push_down_distance = self.push_down_distance.wrapping_add(1);
                        self.next_auto_fall = 0;
                    }
                }
                if pad & PAD_LEFT != 0 {
                    self.try_move(-1, 0);
                }
                if pad & PAD_RIGHT != 0 {
                    self.try_move(1, 0);
                }
                self.next_manual_move -= interval;
                self.manual_duration = self.manual_duration.wrapping_add(interval as u8);
            }
        } else {
            self.moving_manually = false;
            self.next_manual_move = MANUAL_INTERVAL;
            self.manual_duration = 0;
        }

        if pad & PAD_A != 0 {
            if !self.rotate_right_down {
                self.rotate_right_down = true;
                self.rotate(false);
            }
        } else {
            self.rotate_right_down = false;
        }
        if pad & PAD_B != 0 {
            if !self.rotate_left_down {
                self.rotate_left_down = true;
                self.rotate(true);
            }
        } else {
            self.rotate_left_down = false;
        }

        let fall_interval = self.auto_fall_interval();
        if self.next_auto_fall >= fall_interval {
            self.fall_one_line();
            self.next_auto_fall -= fall_interval;
        }
    }

    pub fn finish_first_paint(&mut self) {
        self.first_paint = false;
    }

    fn update_menu(&mut self, pad: u8, start_pressed: bool, frame: u16) {
        let up = pad & PAD_UP != 0;
        let down = pad & PAD_DOWN != 0;
        let left = pad & PAD_LEFT != 0;
        let right = pad & PAD_RIGHT != 0;
        if up && !self.was_up_down {
            self.menu_item = match self.menu_item {
                MenuItem::Random => MenuItem::Speed,
                MenuItem::Level => MenuItem::Random,
                MenuItem::Speed => MenuItem::Level,
            };
        }
        if down && !self.was_down_down {
            self.menu_item = match self.menu_item {
                MenuItem::Random => MenuItem::Level,
                MenuItem::Level => MenuItem::Speed,
                MenuItem::Speed => MenuItem::Random,
            };
        }
        if left && !self.was_left_down {
            self.change_setting(false);
        }
        if right && !self.was_right_down {
            self.change_setting(true);
        }
        self.was_up_down = up;
        self.was_down_down = down;
        self.was_left_down = left;
        self.was_right_down = right;
        if start_pressed || pad & PAD_A != 0 {
            self.start(frame);
        }
    }

    fn change_setting(&mut self, increase: bool) {
        match self.menu_item {
            MenuItem::Random => {
                self.settings.random_mode = match (self.settings.random_mode, increase) {
                    (RandomMode::Random, true) | (RandomMode::Bad, false) => RandomMode::Fair,
                    (RandomMode::Fair, true) => RandomMode::Bad,
                    (RandomMode::Fair, false) => RandomMode::Random,
                    (RandomMode::Bad, true) => RandomMode::Random,
                    (RandomMode::Random, false) => RandomMode::Bad,
                }
            }
            MenuItem::Level => {
                self.settings.start_level =
                    cycle(self.settings.start_level, START_LEVEL_MAX, increase)
            }
            MenuItem::Speed => self.settings.speed = cycle(self.settings.speed, 5, increase),
        }
    }

    fn auto_fall_interval(&self) -> u16 {
        let min_interval = 6 - self.settings.speed as u16;
        let speedup = self.level as u16;
        let max_speedup = 22 - min_interval;
        22 - if speedup > max_speedup {
            max_speedup
        } else {
            speedup
        }
    }

    fn next_random(&mut self) -> u8 {
        let mut value = self.rng;
        value ^= value << 13;
        value ^= value >> 17;
        value ^= value << 5;
        self.rng = value;
        value = value.wrapping_mul(0x9e37_79bb);
        (value >> 24) as u8
    }

    fn random_below(&mut self, max: u8) -> u8 {
        let range = max as u16 + 1;
        let limit = 256 - (256 % range);
        loop {
            let value = self.next_random() as u16;
            if value < limit {
                return (value % range) as u8;
            }
        }
    }

    fn choose_least_picked(&mut self) -> u8 {
        let mut min = self.spawned[0];
        for count in self.spawned.iter().skip(1) {
            if *count < min {
                min = *count;
            }
        }
        let mut choices = [0u8; SHAPE_COUNT];
        let mut count = 0usize;
        for (shape, picked) in self.spawned.iter().enumerate() {
            if *picked == min {
                choices[count] = shape as u8;
                count += 1;
            }
        }
        choices[self.random_below((count - 1) as u8) as usize]
    }

    fn peek_next_piece(&mut self) -> u8 {
        match self.settings.random_mode {
            RandomMode::Random => {
                if self.bag_index >= 1 {
                    self.bag[0] = self.random_below((SHAPE_COUNT - 1) as u8);
                    self.bag_index = 0;
                }
            }
            RandomMode::Fair => {
                if self.bag_index == BAG_SIZE {
                    self.bag_index = 0;
                    for index in 0..BAG_EVEN_SECTION {
                        self.bag[index] = (index % SHAPE_COUNT) as u8;
                    }
                    for index in BAG_EVEN_SECTION..(BAG_SIZE - 1) {
                        self.bag[index] = self.random_below((SHAPE_COUNT - 1) as u8);
                    }
                    self.bag[BAG_SIZE - 1] = self.choose_least_picked();
                    for index in (1..BAG_SIZE).rev() {
                        let other = self.random_below(index as u8) as usize;
                        self.bag.swap(index, other);
                    }
                }
            }
            RandomMode::Bad => {
                if self.bag_index == BAG_SIZE {
                    let max = (BAG_SIZE - 1) as u8;
                    let random = self.random_below(max) as usize;
                    let series = 1 + (random * random / max as usize);
                    let shape = self.random_below((SHAPE_COUNT - 1) as u8);
                    self.bag_index = BAG_SIZE - series;
                    for index in self.bag_index..BAG_SIZE {
                        self.bag[index] = shape;
                    }
                }
            }
        }
        self.bag[self.bag_index]
    }

    fn pop_piece(&mut self) {
        self.bag_index += 1;
    }

    fn spawn_piece(&mut self) {
        let shape_id = self.next_piece as usize;
        self.spawned[shape_id] = self.spawned[shape_id].wrapping_add(1);
        let (shape, min_x, min_y, width, _) = dimensions(SHAPES[shape_id]);
        let mut piece = Piece {
            x: (WIDTH / 2) as i8 - (width / 2) as i8 - min_x as i8,
            y: 0,
            shape,
            design: DESIGNS[shape_id],
        };
        self.next_piece = self.peek_next_piece();
        self.pop_piece();

        let mut found = false;
        for y in (0..=4i8).rev() {
            piece.y = y - min_y as i8;
            if !self.has_collision(piece) {
                found = true;
                break;
            }
        }
        if !found {
            self.is_game_over = true;
            if self.score > self.high_score.score
                || (self.score == self.high_score.score && self.level < self.high_score.level)
            {
                self.high_score = HighScore {
                    score: self.score,
                    level: self.level,
                };
            }
        } else {
            self.piece = piece;
        }
    }

    fn has_collision(&self, piece: Piece) -> bool {
        for y in 0..4 {
            for x in 0..4 {
                if piece.shape[y] & (1 << x) != 0 {
                    let field_x = piece.x + x as i8;
                    let field_y = piece.y + y as i8;
                    if field_x < 0
                        || field_x >= WIDTH as i8
                        || field_y < 0
                        || field_y >= HEIGHT as i8
                        || self.field[field_y as usize][field_x as usize] != 0
                    {
                        return true;
                    }
                }
            }
        }
        false
    }

    fn try_move(&mut self, dx: i8, dy: i8) -> bool {
        if self.is_game_over {
            return false;
        }
        self.piece.x += dx;
        self.piece.y += dy;
        if self.has_collision(self.piece) {
            self.piece.x -= dx;
            self.piece.y -= dy;
            false
        } else {
            true
        }
    }

    fn rotate(&mut self, left: bool) {
        let (rotated, _, _, new_width, new_height) =
            dimensions(rotate_shape(self.piece.shape, left));
        let (_, _, _, old_width, old_height) = dimensions(self.piece.shape);
        let dx = center_offset(old_width as i8, new_width as i8);
        let dy = center_offset(old_height as i8, new_height as i8);
        for (kick_x, kick_y) in KICKS.iter() {
            let x = self.piece.x as i16 + dx as i16 + *kick_x as i16;
            let y = self.piece.y as i16 + dy as i16 + *kick_y as i16;
            if x < 0 || y < 0 || x >= WIDTH as i16 || y >= HEIGHT as i16 {
                continue;
            }
            let candidate = Piece {
                x: x as i8,
                y: y as i8,
                shape: rotated,
                ..self.piece
            };
            if !self.has_collision(candidate) {
                self.piece = candidate;
                return;
            }
        }
    }

    fn fall_one_line(&mut self) -> bool {
        if self.try_move(0, 1) {
            return true;
        }
        for y in 0..4 {
            for x in 0..4 {
                if self.piece.shape[y] & (1 << x) != 0 {
                    let field_x = self.piece.x as usize + x;
                    let field_y = self.piece.y as usize + y;
                    self.field[field_y][field_x] = self.piece.design;
                }
            }
        }
        self.score = self
            .score
            .wrapping_add((self.push_down_distance / 4) as u16);
        self.push_down_distance = 0;
        self.clear_lines();
        self.spawn_piece();
        self.pieces_on_level += 1;
        if self.pieces_on_level >= 15 + self.level as u16 * 2 {
            self.pieces_on_level = 0;
            self.level = self.level.saturating_add(1);
        }
        false
    }

    fn clear_lines(&mut self) {
        let mut cleared = 0u8;
        for y in 0..HEIGHT {
            if self.field[y].iter().all(|cell| *cell != 0) {
                cleared += 1;
                for row in (1..=y).rev() {
                    self.field[row] = self.field[row - 1];
                }
                self.field[0] = [0; WIDTH];
            }
        }
        self.score = self
            .score
            .wrapping_add(10 * cleared as u16 * cleared as u16);
        self.lines = self.lines.wrapping_add(cleared as u16);
    }
}

fn cycle(value: u8, max: u8, increase: bool) -> u8 {
    if increase {
        if value >= max {
            0
        } else {
            value + 1
        }
    } else if value == 0 {
        max
    } else {
        value - 1
    }
}

fn dimensions(shape: [u8; 4]) -> ([u8; 4], usize, usize, usize, usize) {
    let mut min_x = 4usize;
    let mut max_x = 0usize;
    let mut min_y = 4usize;
    let mut max_y = 0usize;
    for (y, row) in shape.iter().enumerate() {
        for x in 0..4 {
            if row & (1 << x) != 0 {
                min_x = min_x.min(x);
                max_x = max_x.max(x);
                min_y = min_y.min(y);
                max_y = max_y.max(y);
            }
        }
    }
    (shape, min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)
}

fn rotate_shape(shape: [u8; 4], left: bool) -> [u8; 4] {
    let (_, min_x, min_y, width, height) = dimensions(shape);
    let size = width.max(height);
    let mut points = [(0usize, 0usize); 16];
    let mut count = 0usize;
    let mut target_min_x = 4usize;
    let mut target_min_y = 4usize;
    for y in 0..height {
        for x in 0..width {
            if shape[min_y + y] & (1 << (min_x + x)) != 0 {
                let (target_x, target_y) = if left {
                    (y, size - 1 - x)
                } else {
                    (size - 1 - y, x)
                };
                points[count] = (target_x, target_y);
                count += 1;
                target_min_x = target_min_x.min(target_x);
                target_min_y = target_min_y.min(target_y);
            }
        }
    }
    let mut result = [0u8; 4];
    for &(x, y) in points[..count].iter() {
        result[y - target_min_y] |= 1 << (x - target_min_x);
    }
    result
}

fn center_offset(old: i8, new: i8) -> i8 {
    let difference = old - new;
    if difference > 0 {
        (difference + 1) / 2
    } else if difference < 0 {
        (difference - 1) / 2
    } else {
        0
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn rotation_round_trip_restores_each_piece() {
        for shape in SHAPES {
            assert_eq!(rotate_shape(rotate_shape(shape, true), false), shape);
        }
    }

    #[test]
    fn clearing_lines_scores_quadratically_and_shifts_rows() {
        let mut game = Game::new(HighScore::default());
        game.field[HEIGHT - 1] = [1; WIDTH];
        game.field[HEIGHT - 2] = [2; WIDTH];
        game.field[HEIGHT - 3][0] = 3;
        game.clear_lines();
        assert_eq!(game.score, 40);
        assert_eq!(game.lines, 2);
        assert_eq!(game.field[HEIGHT - 1][0], 3);
        assert_eq!(game.field[0], [0; WIDTH]);
    }

    #[test]
    fn sideways_motion_is_blocked_by_field_edges() {
        let mut game = Game::new(HighScore::default());
        game.start(0);
        for _ in 0..10 {
            game.try_move(-1, 0);
        }
        let before = game.piece.x;
        assert!(!game.try_move(-1, 0));
        assert_eq!(game.piece.x, before);
    }

    #[test]
    fn menu_can_start_at_a_nonzero_level() {
        let mut game = Game::new(HighScore::default());
        game.update(PAD_DOWN, 0);
        game.update(0, 1);
        game.update(PAD_RIGHT, 2);
        game.update(0, 3);
        game.update(PAD_START, 4);
        assert_eq!(game.level, 1);
        assert_eq!(game.spawned.iter().sum::<u16>(), 1);
    }

    #[test]
    fn start_clears_stale_movement_and_menu_edge_state() {
        let mut game = Game::new(HighScore::default());
        game.moving_manually = true;
        game.rotate_left_down = true;
        game.rotate_right_down = true;
        game.was_up_down = true;
        game.was_down_down = true;
        game.was_left_down = true;
        game.was_right_down = true;
        game.start(0);
        assert!(!game.moving_manually);
        assert!(!game.rotate_left_down);
        assert!(!game.rotate_right_down);
        assert!(!game.was_up_down);
        assert!(!game.was_down_down);
        assert!(!game.was_left_down);
        assert!(!game.was_right_down);
    }

    #[test]
    fn fair_randomizer_guarantees_three_of_each_piece() {
        let mut game = Game::new(HighScore::default());
        game.settings.random_mode = RandomMode::Fair;
        game.start(0);
        for _ in 1..BAG_SIZE {
            game.spawn_piece();
        }
        assert!(game.spawned.iter().all(|count| *count >= 3));
    }
}
