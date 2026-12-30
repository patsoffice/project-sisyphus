//! Creatures, their networks, and the file that carries them.
//!
//! EVERY REFUSAL HERE NAMES A REAL MISTAKE, which is the bar a check
//! has to clear before it earns a place. The stride one is the sharpest:
//! race 2's Muncher lists were read at the wrong stride first, on the
//! authority of `docs/record-format.md`, and the result was a network
//! that parsed, loaded and was wrong. What caught it was exits pointing
//! past the end of their own list, so that is what these assert.

use level_editor_core::enemy::{Enemy, EnemyError, Kind, Node};
use level_editor_core::format;
use level_editor_core::lattice::Cell;
use level_editor_core::level::{Level, LevelError};

fn cell(row: i32, col: i32) -> Cell {
    Cell { row, col }
}

/// A two-node Muncher patrol: 0 to 1 and back.
fn muncher() -> Enemy {
    Enemy {
        kind: Kind::Muncher,
        cell: cell(4, 3),
        span_lo: 5,
        span_hi: 30,
        nodes: vec![
            Node {
                cell: cell(4, 3),
                exits: vec![1],
            },
            Node {
                cell: cell(4, 4),
                exits: vec![0],
            },
        ],
    }
}

/// A two-node steel marble, four exits a node as its type requires.
fn steelie() -> Enemy {
    Enemy {
        kind: Kind::Steelie,
        cell: cell(2, 2),
        span_lo: 0,
        span_hi: 31,
        nodes: vec![
            Node {
                cell: cell(2, 2),
                exits: vec![1, 1, 1, 1],
            },
            Node {
                cell: cell(2, 3),
                exits: vec![0, 0, 0, 0],
            },
        ],
    }
}

fn flat(rows: i32) -> Level {
    let mut level = Level::new(rows);
    for c in level.lattice().cells().collect::<Vec<_>>() {
        level.set_cell(c, 100).unwrap();
    }
    level
}

#[test]
fn the_type_numbers_are_the_cartridges() {
    assert_eq!(Kind::Steelie.number(), 2);
    assert_eq!(Kind::Muncher.number(), 4);
    assert_eq!(Kind::from_number(2), Some(Kind::Steelie));
    assert_eq!(Kind::from_number(4), Some(Kind::Muncher));
    // $0E is the acid pool, which spawns in waves off a four-byte node
    // of a different shape; it is not carried here and must not load as
    // one of these two.
    assert_eq!(Kind::from_number(0x0E), None);
    assert_eq!(Kind::from_number(0), None);
}

#[test]
fn the_exit_count_is_per_type() {
    assert_eq!(Kind::Steelie.exits(), 4, "six-byte node, four exits");
    assert_eq!(Kind::Muncher.exits(), 1, "four-byte node, one next");
}

#[test]
fn a_sound_network_passes() {
    muncher().check().unwrap();
    steelie().check().unwrap();
}

#[test]
fn an_exit_past_the_end_is_refused() {
    // THE MIS-STRIDE SIGNATURE. Reading a four-byte Muncher list at six
    // bytes produces exactly this: indices that are really coordinates.
    let mut e = muncher();
    e.nodes[1].exits = vec![9];
    assert_eq!(
        e.check(),
        Err(EnemyError::ExitOutOfRange {
            node: 1,
            exit: 9,
            nodes: 2
        })
    );
}

#[test]
fn a_muncher_with_a_steel_marbles_exits_is_refused() {
    let mut e = muncher();
    e.nodes[0].exits = vec![1, 1, 1, 1];
    assert_eq!(
        e.check(),
        Err(EnemyError::WrongExitCount {
            node: 0,
            got: 4,
            want: 1
        })
    );
}

#[test]
fn a_spawn_that_is_not_node_zero_is_refused() {
    let mut e = muncher();
    e.cell = cell(9, 9);
    assert_eq!(
        e.check(),
        Err(EnemyError::SpawnNotHead {
            spawn: cell(9, 9),
            head: cell(4, 3),
        })
    );
}

#[test]
fn an_empty_network_is_refused() {
    let mut e = muncher();
    e.nodes.clear();
    assert_eq!(e.check(), Err(EnemyError::Empty));
}

#[test]
fn the_extent_is_the_hull_of_the_nodes() {
    assert_eq!(muncher().extent(), Some((4, 4, 3, 4)));
    assert_eq!(steelie().extent(), Some((2, 2, 2, 3)));
}

#[test]
fn a_level_refuses_a_node_off_the_lattice() {
    let mut level = flat(8);
    let mut e = muncher();
    e.nodes[1].cell = cell(500, 0);
    assert_eq!(
        level.add_enemy(e),
        Err(LevelError::NoSuchCell(cell(500, 0)))
    );
    assert!(level.enemies().is_empty(), "nothing is kept on refusal");
}

#[test]
fn a_level_refuses_a_broken_network_before_it_looks_at_the_lattice() {
    let mut level = flat(8);
    let mut e = muncher();
    e.nodes[0].exits = vec![7];
    match level.add_enemy(e) {
        Err(LevelError::BadEnemy(_)) => {}
        other => panic!("expected a network refusal, got {other:?}"),
    }
}

#[test]
fn enemies_survive_a_round_trip() {
    let mut level = flat(8);
    level.add_enemy(steelie()).unwrap();
    level.add_enemy(muncher()).unwrap();

    let text = format::write(&level);
    let back = format::parse(&text).expect("the written file parses");

    assert_eq!(back.enemies().len(), 2);
    assert_eq!(back.enemies()[0], steelie());
    assert_eq!(back.enemies()[1], muncher());
    // THE SECOND TRIP IS THE REAL CHECK: a writer that loses a field
    // and a reader that defaults it agree with each other on one pass.
    assert_eq!(format::write(&back), text);
}

#[test]
fn a_level_with_no_enemies_writes_no_section() {
    let text = format::write(&flat(4));
    assert!(!text.contains("\nenemy\n"), "no bare head when empty");
    assert!(!text.contains("\nroam\n"));
}

#[test]
fn a_roam_line_naming_a_missing_enemy_is_refused() {
    let mut level = flat(8);
    level.add_enemy(muncher()).unwrap();
    let text = format::write(&level).replace("\n0 0 4 3 1", "\n3 0 4 3 1");
    let err = format::parse(&text).expect_err("enemy 3 does not exist");
    assert!(
        err.message.contains("enemy 3"),
        "the message names the index: {err}"
    );
}

#[test]
fn a_missing_node_is_refused() {
    let mut level = flat(8);
    level.add_enemy(muncher()).unwrap();
    // Drop the second node's line, leaving the count claiming two.
    let text: String = format::write(&level)
        .lines()
        .filter(|l| *l != "0 1 4 4 0")
        .collect::<Vec<_>>()
        .join("\n");
    let err = format::parse(&text).expect_err("node 1 is missing");
    assert!(
        err.message.contains("node 1 is missing"),
        "the message names the node: {err}"
    );
}

#[test]
fn a_repeated_node_is_refused() {
    let mut level = flat(8);
    level.add_enemy(muncher()).unwrap();
    let text = format::write(&level).replace("\n0 1 4 4 0", "\n0 1 4 4 0\n0 1 4 4 0");
    let err = format::parse(&text).expect_err("node 1 is given twice");
    assert!(
        err.message.contains("already given"),
        "the message says it is a repeat: {err}"
    );
}

#[test]
fn an_unknown_type_is_refused_rather_than_carried() {
    let mut level = flat(8);
    level.add_enemy(muncher()).unwrap();
    let text = format::write(&level).replace("\n4 4 3 5 30 2", "\n14 4 3 5 30 2");
    let err = format::parse(&text).expect_err("type 14 is not carried");
    assert!(
        err.message.contains("14"),
        "the message names the type: {err}"
    );
}
