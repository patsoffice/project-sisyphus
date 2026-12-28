//! Atari's tables, read from the decoded images at run time.
//!
//! NOTHING HERE IS COMMITTED AND NOTHING IS GENERATED INTO THE REPO.
//! `atari-assets/` is gitignored in the port's checkout and every
//! header it holds opens with "do not edit, do not commit", so this
//! module reads the images from a directory the caller names and the
//! editor carries no cartridge bytes at all.
//!
//! Two images, and they are not interchangeable:
//!
//! - `marble_program.bin` maps 1:1 to CPU addresses and holds the
//!   unbanked program, which is where the difference table, the level
//!   directory and the headers are.
//! - `slapstic.bin` is the 32K behind the `$080000` window, four banks
//!   of 8K, which is where a level's key and search tables are.
//!
//! The window reads UNMAPPED once a level is built, so a live read
//! answers nothing and the decoded image is the only way in.

use std::path::{Path, PathBuf};

/// The slapstic window's base and the size of one bank.
pub const WINDOW: u32 = 0x08_0000;
pub const BANK: usize = 0x2000;

/// `sis_difftab`: a band index per difference.
pub const DIFFTAB_ADDR: u32 = 0x1_EC28;

/// The six-long directory of level headers.
pub const DIRECTORY_ADDR: u32 = 0x2_BE00;
pub const LEVELS: usize = 6;

/// The environment variable naming the assets directory.
///
/// An env var rather than a default path, which is the port's own
/// arrangement for data it cannot commit: `check-phosphor` takes
/// `MAME_ROMS=` the same way, and for the same reason.
pub const ASSETS_ENV: &str = "SIS_ATARI_ASSETS";

/// What the difference table's first sixteen bytes must read.
///
/// READ LIVE FROM THE BOARD at `$1EC28` and then written down here, so
/// an image whose mapping is wrong is refused instead of answering.
/// `program.bin` IS SUCH AN IMAGE: it carries these same bytes a whole
/// `$10000` lower, at file offset `$EC28`, and reading the table at the
/// address answers band indices that are wrong by three bands and look
/// entirely well formed. That mistake put 20 of race 1's codes outside
/// the cartridge's table instead of 1, with every one of them a
/// plausible band code carrying correct corner flags.
const DIFFTAB_HEAD: [u8; 16] = [
    0xFF, 0xFF, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x03, 0x00, 0x04, 0x00, 0x05, 0x00, 0x06,
];

/// What went wrong reading the images.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Error {
    /// The directory the caller named, and why it could not be read.
    Io(String),
    /// An image does not map the way this module needs it to.
    Mapping(String),
    /// A table read back as something it cannot be.
    Shape(String),
    /// No bank of the slapstic image holds a usable table, or more than
    /// one does.
    Bank(String),
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Self::Io(m) | Self::Mapping(m) | Self::Shape(m) | Self::Bank(m) => write!(f, "{m}"),
        }
    }
}

impl std::error::Error for Error {}

fn io(path: &Path, e: std::io::Error) -> Error {
    Error::Io(format!("{}: {e}", path.display()))
}

/// A level header's fields, as far as the stamp chain needs them.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Header {
    pub addr: u32,
    /// `+$00`, the key table the general path searches.
    pub keytab: u32,
    /// `+$0C`, the run-length stream of height references.
    pub refs: u32,
    /// `+$18`, rows in the lattice.
    pub rows: u16,
    /// `+$24`, entries in the search table.
    pub search_count: u16,
    /// `+$26`, the search table's base.
    pub search_tab: u32,
}

/// A level's own two tables, plus the per-row references.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct LevelTables {
    pub header: Header,
    /// Which slapstic bank the tables were found in.
    pub bank: usize,
    /// `+$00`, longs with the `$FFFFFFFF` terminator kept: the general
    /// path walks onto it, so dropping it would break the walk.
    pub keys: Vec<u32>,
    /// `+$26`, ascending.
    pub search: Vec<u16>,
    /// One height reference per row, the `+$0C` stream expanded.
    pub references: Vec<i16>,
}

/// The decoded images, read once.
#[derive(Clone, Debug)]
pub struct Assets {
    program: Vec<u8>,
    slapstic: Vec<u8>,
}

impl Assets {
    /// Read the images out of a directory.
    pub fn open(dir: impl AsRef<Path>) -> Result<Self, Error> {
        let dir = dir.as_ref();
        let program_path = dir.join("marble_program.bin");
        let slapstic_path = dir.join("slapstic.bin");

        let program = std::fs::read(&program_path).map_err(|e| io(&program_path, e))?;
        let slapstic = std::fs::read(&slapstic_path).map_err(|e| io(&slapstic_path, e))?;

        let assets = Self { program, slapstic };
        assets.check_mapping(&program_path)?;
        if !assets.slapstic.len().is_multiple_of(BANK) || assets.slapstic.is_empty() {
            return Err(Error::Mapping(format!(
                "{} is {} bytes, not a whole number of {BANK} byte banks",
                slapstic_path.display(),
                assets.slapstic.len()
            )));
        }
        Ok(assets)
    }

    /// From `SIS_ATARI_ASSETS`, or `Ok(None)` when it is not set.
    ///
    /// `None` rather than an error, so a caller can say plainly that
    /// the check was not run. A test that treats the absence as a pass
    /// is the thing to avoid, which is why the race 1 comparison is
    /// `#[ignore]` instead of conditional.
    pub fn from_env() -> Result<Option<Self>, Error> {
        match std::env::var_os(ASSETS_ENV) {
            None => Ok(None),
            Some(dir) => Self::open(PathBuf::from(dir)).map(Some),
        }
    }

    fn check_mapping(&self, path: &Path) -> Result<(), Error> {
        let at = DIFFTAB_ADDR as usize;
        let got = self
            .program
            .get(at..at + DIFFTAB_HEAD.len())
            .ok_or_else(|| {
                Error::Mapping(format!(
                    "{} is {} bytes, too short to hold ${DIFFTAB_ADDR:X}",
                    path.display(),
                    self.program.len()
                ))
            })?;
        if got != DIFFTAB_HEAD {
            let found = self
                .program
                .windows(DIFFTAB_HEAD.len())
                .position(|w| w == DIFFTAB_HEAD);
            let hint = match found {
                Some(off) => format!(
                    "; the difference table's bytes are at file offset ${off:X}, \
                     so this image is ${:X} off",
                    DIFFTAB_ADDR as usize - off
                ),
                None => String::from("; the difference table is not in this image at all"),
            };
            return Err(Error::Mapping(format!(
                "{} does not map 1:1: ${DIFFTAB_ADDR:X} reads {}{hint}. \
                 marble_program.bin is the image that maps 1:1; program.bin is not",
                path.display(),
                got.iter()
                    .map(|b| format!("{b:02X}"))
                    .collect::<Vec<_>>()
                    .join(" ")
            )));
        }
        Ok(())
    }

    fn u16_at(&self, addr: u32) -> Result<u16, Error> {
        let at = addr as usize;
        let b = self.program.get(at..at + 2).ok_or_else(|| {
            Error::Shape(format!("${addr:X} is past the end of the program image"))
        })?;
        Ok(u16::from_be_bytes([b[0], b[1]]))
    }

    fn u32_at(&self, addr: u32) -> Result<u32, Error> {
        let at = addr as usize;
        let b = self.program.get(at..at + 4).ok_or_else(|| {
            Error::Shape(format!("${addr:X} is past the end of the program image"))
        })?;
        Ok(u32::from_be_bytes([b[0], b[1], b[2], b[3]]))
    }

    /// `$1EC28`, indexed by the difference between two corner values.
    pub fn difftab(&self) -> Result<Vec<i16>, Error> {
        let mut out = Vec::with_capacity(0x100);
        for i in 0..0x100u32 {
            out.push(self.u16_at(DIFFTAB_ADDR + i * 2)? as i16);
        }
        Ok(out)
    }

    /// The six level-header addresses at `$2BE00`.
    pub fn directory(&self) -> Result<Vec<u32>, Error> {
        let mut out = Vec::with_capacity(LEVELS);
        for i in 0..LEVELS as u32 {
            out.push(self.u32_at(DIRECTORY_ADDR + i * 4)?);
        }
        Ok(out)
    }

    /// One level's header, by index from zero.
    pub fn header(&self, level: usize) -> Result<Header, Error> {
        let dir = self.directory()?;
        let addr = *dir
            .get(level)
            .ok_or_else(|| Error::Shape(format!("level {level} is not one of the {LEVELS}")))?;
        Ok(Header {
            addr,
            keytab: self.u32_at(addr)?,
            refs: self.u32_at(addr + 0x0C)?,
            rows: self.u16_at(addr + 0x18)?,
            search_count: self.u16_at(addr + 0x24)?,
            search_tab: self.u32_at(addr + 0x26)?,
        })
    }

    /// `+$0C` expanded: word pairs of a count and a value, until a
    /// count of zero.
    ///
    /// Checked against `+$18`, because the two are independent
    /// statements of the same number and a stream that does not expand
    /// to the row count has been read wrong.
    pub fn references(&self, header: &Header) -> Result<Vec<i16>, Error> {
        let mut out = Vec::new();
        let mut at = header.refs;
        loop {
            let count = self.u16_at(at)?;
            let value = self.u16_at(at + 2)? as i16;
            at += 4;
            if count == 0 {
                break;
            }
            if out.len() + count as usize > 0x1000 {
                return Err(Error::Shape(format!(
                    "the reference stream at ${:X} expands past 4096 rows",
                    header.refs
                )));
            }
            out.extend(std::iter::repeat_n(value, count as usize));
        }
        if out.len() != header.rows as usize {
            return Err(Error::Shape(format!(
                "the reference stream at ${:X} expands to {} rows, but +$18 says {}",
                header.refs,
                out.len(),
                header.rows
            )));
        }
        Ok(out)
    }

    fn bank_slice(&self, bank: usize, addr: u32, len: usize) -> Option<&[u8]> {
        let off = bank * BANK + (addr.checked_sub(WINDOW)? as usize);
        self.slapstic.get(off..off + len)
    }

    /// A level's key and search tables, and the bank they came from.
    ///
    /// THE BANK IS FOUND, NOT ASSUMED. The window holds four 8K banks
    /// and nothing in the image says which one a given level's tables
    /// are in, so every bank is tried and the one that reads as a
    /// well formed pair wins: the search table must be strictly
    /// ascending, because the search walks it that way, and the key
    /// table must terminate. Exactly one bank has to qualify. Race 1's
    /// tables are in bank 0 and no other bank comes close, but that is
    /// a measurement of race 1 rather than a rule, so an ambiguous or
    /// empty answer is an error instead of a default.
    pub fn level_tables(&self, level: usize) -> Result<LevelTables, Error> {
        let header = self.header(level)?;
        let banks = self.slapstic.len() / BANK;
        let mut found: Vec<(usize, Vec<u32>, Vec<u16>)> = Vec::new();

        for bank in 0..banks {
            let Some(search) = self.read_search(bank, &header) else {
                continue;
            };
            if !search.windows(2).all(|w| w[0] < w[1]) {
                continue;
            }
            let Some(keys) = self.read_keys(bank, &header) else {
                continue;
            };
            found.push((bank, keys, search));
        }

        match found.len() {
            1 => {
                let (bank, keys, search) = found.pop().expect("one");
                let references = self.references(&header)?;
                Ok(LevelTables {
                    header,
                    bank,
                    keys,
                    search,
                    references,
                })
            }
            0 => Err(Error::Bank(format!(
                "no bank of the slapstic image reads as level {level}'s tables: \
                 the search table at ${:X} is not ascending in any of the {banks}",
                header.search_tab
            ))),
            n => Err(Error::Bank(format!(
                "{n} banks read as level {level}'s tables, so which one holds \
                 them is not decided by the data"
            ))),
        }
    }

    fn read_search(&self, bank: usize, header: &Header) -> Option<Vec<u16>> {
        let count = header.search_count as usize;
        if count == 0 {
            return None;
        }
        let raw = self.bank_slice(bank, header.search_tab, count * 2)?;
        Some(
            raw.as_chunks::<2>()
                .0
                .iter()
                .map(|c| u16::from_be_bytes(*c))
                .collect(),
        )
    }

    fn read_keys(&self, bank: usize, header: &Header) -> Option<Vec<u32>> {
        let mut out = Vec::new();
        for i in 0..0x400usize {
            let raw = self.bank_slice(bank, header.keytab + (i * 4) as u32, 4)?;
            let v = u32::from_be_bytes([raw[0], raw[1], raw[2], raw[3]]);
            out.push(v);
            if v == 0xFFFF_FFFF {
                return Some(out);
            }
        }
        None
    }
}
