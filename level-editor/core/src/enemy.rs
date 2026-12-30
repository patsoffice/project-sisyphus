//! The creatures a race spawns, and the networks they roam.
//!
//! NOT PART OF THE LEVEL BLOB, and that is the first thing to know
//! about them. The height field is reached through the directory at
//! `$2BE00`, while the four spawn tables sit BELOW every level blob and
//! are reached by a hardcoded immediate. They are per-level data
//! indexed by the level number, and they are not level geometry, so
//! nothing in the cells section implies them and editing the terrain
//! under a creature does not move it.
//!
//! WHAT THE ROM GIVES EACH SPAWN is a tile, a trigger span, and a
//! pointer to a node list. The tile is only where the creature APPEARS;
//! the node list is the network it then walks, so the roam area is a
//! GRAPH and not a rectangle. A bounding box over the nodes is a
//! summary for a human, never the thing itself: two of race 2's
//! Munchers have overlapping boxes and disjoint networks, because they
//! patrol opposite sides of the same stretch.
//!
//! THE NODE STRIDE IS PER TYPE, which `docs/record-format.md` gets
//! wrong: it says the six-byte node is what "types 2 and 4 walk". Read
//! at six bytes, race 2's three Muncher lists give coordinates off the
//! course and exit indices past the end of their own list; read at
//! four they are consistent and every node lands on painted ground.
//! Type 2 really is six bytes with four exits. See `Kind::exits`.

use crate::lattice::Cell;

/// Which creature a spawn makes, by the cartridge's own type number.
///
/// THE NUMBERS ARE ATARI'S, not ours, because they are what the spawn
/// tables are indexed and dispatched by. Naming them `Steelie` and
/// `Muncher` without carrying the number would leave the file unable
/// to say which table row it came from.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    /// Type 2: a steel marble, which pursues. Six-byte nodes, four
    /// exits each, so it can choose.
    Steelie,
    /// Type 4: a Muncher, which patrols. Four-byte nodes with one
    /// `next`, so its route is a fixed walk.
    Muncher,
}

impl Kind {
    /// The cartridge's type number.
    pub fn number(self) -> u8 {
        match self {
            Kind::Steelie => 2,
            Kind::Muncher => 4,
        }
    }

    /// The type a number names, if it is one this carries.
    pub fn from_number(n: u8) -> Option<Kind> {
        match n {
            2 => Some(Kind::Steelie),
            4 => Some(Kind::Muncher),
            _ => None,
        }
    }

    /// How many exits every node of this type's network carries.
    ///
    /// A CHECK RATHER THAN A CONVENIENCE. The stride is what separates
    /// a correct read of a node list from a garbled one, so a file
    /// giving four exits for a Muncher is describing something the
    /// cartridge cannot hold and is refused.
    pub fn exits(self) -> usize {
        match self {
            Kind::Steelie => 4,
            Kind::Muncher => 1,
        }
    }
}

/// One node of a roam network.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Node {
    /// Where the node is, in lattice coordinates.
    pub cell: Cell,
    /// Indices back into the owning enemy's node list, `Kind::exits`
    /// of them.
    pub exits: Vec<u8>,
}

/// One creature the race spawns.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Enemy {
    pub kind: Kind,
    /// Where it appears: node 0's cell, carried here so a reader does
    /// not have to walk into the network to find the spawn.
    pub cell: Cell,
    /// The trigger span, `span_lo`..`span_hi` in the cartridge's own
    /// units. The creature is not spawned until the course has
    /// scrolled into this band.
    pub span_lo: u8,
    pub span_hi: u8,
    /// The network it roams, node 0 first.
    pub nodes: Vec<Node>,
}

/// Why an enemy was refused.
///
/// `Copy`, so `LevelError` can carry one and stay `Copy` itself. Every
/// field here is a number or a `Cell`; nothing needs an allocation, and
/// a `String` message would have cost the whole error type its
/// cheapness for no information a caller cannot format on demand.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum EnemyError {
    /// An exit names a node the list does not have.
    ExitOutOfRange { node: usize, exit: u8, nodes: usize },
    /// A node carries the wrong number of exits for its type.
    WrongExitCount {
        node: usize,
        got: usize,
        want: usize,
    },
    /// The spawn cell and node 0 disagree.
    SpawnNotHead { spawn: Cell, head: Cell },
    /// No nodes at all, so there is no spawn point to read.
    Empty,
}

impl std::fmt::Display for EnemyError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::ExitOutOfRange { node, exit, nodes } => write!(
                f,
                "node {node} exits to {exit}, but the network has {nodes} node(s)"
            ),
            Self::WrongExitCount { node, got, want } => {
                write!(f, "node {node} has {got} exit(s); this type carries {want}")
            }
            Self::SpawnNotHead { spawn, head } => write!(
                f,
                "spawn is (row {}, col {}) but node 0 is (row {}, col {})",
                spawn.row, spawn.col, head.row, head.col
            ),
            Self::Empty => write!(f, "no roam nodes, so there is no spawn point"),
        }
    }
}

impl std::error::Error for EnemyError {}

impl Enemy {
    /// Whether the network is one the cartridge could hold.
    ///
    /// EVERY ARM OF THIS CAN FIRE. An exit past the end is what a
    /// mis-strided read produces; a wrong exit count is what reading a
    /// Muncher as a steel marble produces; and a spawn that is not
    /// node 0 is what a hand edit of one line and not the other
    /// produces.
    pub fn check(&self) -> Result<(), EnemyError> {
        let Some(head) = self.nodes.first() else {
            return Err(EnemyError::Empty);
        };
        if head.cell != self.cell {
            return Err(EnemyError::SpawnNotHead {
                spawn: self.cell,
                head: head.cell,
            });
        }
        let want = self.kind.exits();
        for (i, node) in self.nodes.iter().enumerate() {
            if node.exits.len() != want {
                return Err(EnemyError::WrongExitCount {
                    node: i,
                    got: node.exits.len(),
                    want,
                });
            }
            for &exit in &node.exits {
                if usize::from(exit) >= self.nodes.len() {
                    return Err(EnemyError::ExitOutOfRange {
                        node: i,
                        exit,
                        nodes: self.nodes.len(),
                    });
                }
            }
        }
        Ok(())
    }

    /// The rows and columns the network covers, as
    /// `(row_lo, row_hi, col_lo, col_hi)`.
    ///
    /// A SUMMARY AND NOT THE ROAM AREA. The creature walks the edges,
    /// so a cell inside this box need never be visited.
    pub fn extent(&self) -> Option<(i32, i32, i32, i32)> {
        let first = self.nodes.first()?;
        let mut lo = (first.cell.row, first.cell.col);
        let mut hi = lo;
        for node in &self.nodes {
            lo.0 = lo.0.min(node.cell.row);
            lo.1 = lo.1.min(node.cell.col);
            hi.0 = hi.0.max(node.cell.row);
            hi.1 = hi.1.max(node.cell.col);
        }
        Some((lo.0, hi.0, lo.1, hi.1))
    }
}
