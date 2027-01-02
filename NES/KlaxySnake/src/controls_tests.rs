use crate::controls::{Controls, Direction, Input, PlayerAction};

#[test]
fn start_input_resets_the_game() {
    let mut controls = Controls::new();
    let input = Input {
        start: true,
        up: true,
        ..Input::default()
    };

    assert!(matches!(
        controls.process_input(&input),
        Some(PlayerAction::Reset)
    ));
}

#[test]
fn directional_input_emits_a_turn() {
    let cases = [
        (
            Direction::Up,
            Input {
                up: true,
                ..Input::default()
            },
        ),
        (
            Direction::Down,
            Input {
                down: true,
                ..Input::default()
            },
        ),
        (
            Direction::Left,
            Input {
                left: true,
                ..Input::default()
            },
        ),
        (
            Direction::Right,
            Input {
                right: true,
                ..Input::default()
            },
        ),
    ];

    for (expected, input) in cases {
        let mut controls = Controls::new();

        assert!(matches!(
            controls.process_input(&input),
            Some(PlayerAction::Turn(actual)) if actual == expected
        ));
    }
}

#[test]
fn no_input_before_a_turn_emits_no_action() {
    let mut controls = Controls::new();

    assert!(controls.process_input(&Input::default()).is_none());
}
