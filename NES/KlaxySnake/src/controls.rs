#[derive(Default, Clone, Copy)]
pub struct Input {
    pub up: bool,
    pub left: bool,
    pub down: bool,
    pub right: bool,
    pub start: bool,
}

#[derive(Copy, Clone, PartialEq)]
pub enum Direction {
    Up,
    Left,
    Down,
    Right,
}

impl Direction {
    pub fn opposite(&self) -> Self {
        match self {
            Self::Up => Self::Down,
            Self::Down => Self::Up,
            Self::Left => Self::Right,
            Self::Right => Self::Left,
        }
    }
}

pub enum PlayerAction {
    Turn(Direction),
    Reset,
}

pub struct Controls {
    previous_direction: Option<Direction>,
}

impl Controls {
    pub fn new() -> Self {
        Self {
            previous_direction: None,
        }
    }

    pub fn process_input(&mut self, input: &Input) -> Option<PlayerAction> {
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
