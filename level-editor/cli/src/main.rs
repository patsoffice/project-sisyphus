//! `level-editor`: look at a level file from a terminal.
//!
//! Authoring happens over MCP, but reading a level back does not need
//! a protocol, and tracing a race is a loop of edit, look, edit. That
//! loop ran on `cargo run --example` and a pile of throwaway scripts
//! until this existed.
//!
//! The engine is in `level-editor-core`. This crate parses arguments,
//! reads a file and writes a PNG, and holds no geometry of its own.

use std::path::{Path, PathBuf};
use std::process::ExitCode;

mod parity;

/// How many pixels wide the arcade draws one cell.
///
/// A cell is a diamond 16 across and 8 tall, which is the 2:1 ratio
/// that fixes the caster's 30 degree elevation. A comparison against
/// the reference map is only meaningful at this scale.
const ARCADE_CELL_PIXELS: f64 = 16.0;

use clap::{Args, Parser, Subcommand};
use level_editor_core::level::Level;
use level_editor_core::{format, png, raycast, render};
use level_editor_stamp::{classify, playfield, rebuild, romdata, tiles};

#[derive(Parser)]
#[command(
    name = "level-editor",
    about = "Read and render a Marble Madness level file"
)]
struct Cli {
    #[command(subcommand)]
    command: Command,
}

#[derive(Subcommand)]
enum Command {
    /// Draw the level to a PNG.
    Render(RenderArgs),
    /// Print the level's ASCII map and its cell counts.
    Map(MapArgs),
    /// Derive the stamps the level needs, and compare them with a
    /// race's own table in the cartridge.
    Stamps(StampsArgs),
    /// Decode the cartridge's tile art and draw a sheet of it.
    Tilesheet(TilesheetArgs),
    /// Draw a board's playfield tilemap with the cartridge's own art.
    Tilemap(TilemapArgs),
    /// Compare every row against a board's terrain store, and
    /// optionally correct the level to match it.
    Sweep(SweepArgs),
    /// Compare a render's silhouette against the arcade's own art.
    Parity(ParityArgs),
    /// Cut a render into 8x8 tiles and count the distinct ones.
    Decompose(DecomposeArgs),
    /// Write a blank decal and the facet grid to draw it against.
    Template(TemplateArgs),
    /// Bring a drawn decal down to its finished size.
    Downsample(DownsampleArgs),
}

#[derive(Args)]
struct TemplateArgs {
    /// Where to write the blank art. Its guide goes beside it, with
    /// "-guide" on the stem.
    out: PathBuf,
    /// How many facets the decal spans, as WIDExTALL. The same pair a
    /// decal line carries.
    #[arg(long)]
    cells: String,
    /// Pixels to a facet. The default is for drawing in; `downsample`
    /// is what brings a drawing down to the 8 that finished art uses.
    #[arg(long, default_value_t = level_editor_art::template::DRAFT)]
    pixels: u32,
}

#[derive(Args)]
struct DownsampleArgs {
    /// The drawing to reduce.
    art: PathBuf,
    /// Where to write the reduced art.
    #[arg(long, short)]
    out: PathBuf,
    /// How many facets the decal spans, as WIDExTALL.
    #[arg(long)]
    cells: String,
    /// Pixels to a facet in the result.
    #[arg(long, default_value_t = level_editor_art::template::SCALE)]
    pixels: u32,
}

/// A WIDExTALL pair, as `--cells` spells one.
fn span(text: &str) -> Result<(u32, u32), String> {
    let (w, h) = text
        .split_once(['x', 'X'])
        .ok_or_else(|| format!("a span is written WIDExTALL, and {text:?} has no x in it"))?;
    let read = |s: &str| {
        s.trim()
            .parse::<u32>()
            .map_err(|_| format!("{s:?} is not a number of facets"))
    };
    Ok((read(w)?, read(h)?))
}

fn template(args: &TemplateArgs) -> Result<(), String> {
    use level_editor_art::template;
    let cells = span(&args.cells)?;
    let blank = template::canvas(cells, args.pixels)?;
    level_editor_art::save(&blank, &args.out)?;
    let guide = template::guide(cells, args.pixels)?;
    let beside = {
        let stem = args
            .out
            .file_stem()
            .map(|s| s.to_string_lossy().into_owned())
            .unwrap_or_else(|| "template".into());
        let ext = args
            .out
            .extension()
            .map(|s| s.to_string_lossy().into_owned())
            .unwrap_or_else(|| "png".into());
        args.out.with_file_name(format!("{stem}-guide.{ext}"))
    };
    level_editor_art::save(&guide, &beside)?;
    println!(
        "{}: {}x{} for {}x{} facets at {} pixels each",
        args.out.display(),
        blank.width(),
        blank.height(),
        cells.0,
        cells.1,
        args.pixels
    );
    println!("{}: the facet grid, to lay over it", beside.display());
    println!(
        "draw in the first, then: downsample {} --cells {}x{}",
        args.out.display(),
        cells.0,
        cells.1
    );
    Ok(())
}

fn downsample(args: &DownsampleArgs) -> Result<(), String> {
    let cells = span(&args.cells)?;
    let drawn = level_editor_art::load(&args.art)?;
    let small = level_editor_art::template::downsample(&drawn, cells, args.pixels)?;
    level_editor_art::save(&small, &args.out)?;
    println!(
        "{} {}x{} -> {} {}x{}",
        args.art.display(),
        drawn.width(),
        drawn.height(),
        args.out.display(),
        small.width(),
        small.height()
    );
    Ok(())
}

#[derive(Args)]
struct DecomposeArgs {
    /// The level file to render.
    level: PathBuf,
    /// Rays a pixel. Atari's 16 blend across a facet's edge, which
    /// makes neighboring tiles differ in their last bit and so never
    /// dedupe; 1 is what the vocabulary question wants asked first.
    #[arg(long, default_value_t = 1)]
    samples: u32,
    /// Quantize each channel to this many levels before cutting, or
    /// 0 to cut the render as it is.
    #[arg(long, default_value_t = 0)]
    levels: u32,
    /// Leave the cast shadows out. A shadow's edge runs wherever the
    /// geometry throws it rather than along the lattice, so it is a
    /// prime suspect for cutting tiles nothing else matches.
    #[arg(long)]
    no_shadows: bool,
    /// Leave the facet outlines out.
    #[arg(long)]
    no_pattern: bool,
    #[arg(long, default_value_t = 420)]
    width: u32,
    #[arg(long, default_value_t = 780)]
    height: u32,
}

#[derive(Args)]
struct ParityArgs {
    /// The level file to render.
    level: PathBuf,
    /// A PNG of the arcade's course. Not in this repo: pass a path.
    #[arg(long)]
    reference: PathBuf,
    /// Write the comparison picture here.
    #[arg(long)]
    overlay: Option<PathBuf>,
    /// Fail unless the silhouettes agree at least this well.
    #[arg(long)]
    floor: Option<f64>,
    /// Report what pen the arcade uses where we draw each shade.
    /// Renders with one ray a pixel, since Atari's sixteen blend
    /// across a facet's edge and would pair a shade we never chose
    /// against a pen that belongs to the facet next door.
    #[arg(long)]
    transfer: bool,
    /// The render to compare, which must be large enough to hold the
    /// course at arcade scale.
    #[arg(long, default_value_t = 420)]
    width: u32,
    #[arg(long, default_value_t = 780)]
    height: u32,
}

#[derive(Args)]
struct SweepArgs {
    /// The level file to check.
    level: PathBuf,
    /// Where the decoded cartridge images are.
    #[arg(long)]
    assets: Option<PathBuf>,
    /// Which race's tables to compare against.
    #[arg(long, default_value_t = 1)]
    race: usize,
    /// A hexdump of the board's playfield and spill bands.
    #[arg(long)]
    dump: PathBuf,
    /// Write a corrected level here. Without it nothing is changed.
    #[arg(long)]
    out: Option<PathBuf>,
    /// How many disagreements to list.
    #[arg(long, default_value_t = 20)]
    list: usize,
}

#[derive(Args)]
struct TilemapArgs {
    /// A MAME style romset directory holding the loose chips.
    #[arg(long)]
    roms: PathBuf,
    /// A hexdump of consecutive $80 rows of playfield RAM.
    #[arg(long)]
    dump: PathBuf,
    /// A hexdump of palette RAM. Without one the pens are drawn as
    /// grays, which says what the chips hold and not what was shown.
    #[arg(long)]
    palette: Option<PathBuf>,
    /// The palette index the palette dump starts at. $B00200 is $100.
    #[arg(long, default_value = "0x100")]
    palette_base: String,
    /// Where to write the PNG.
    #[arg(long)]
    out: PathBuf,
    /// The $860001 latch's bit 2, which picks the tile bank half.
    #[arg(long, default_value_t = 0)]
    tile_bank: usize,
    /// Magnify by this whole number, nearest neighbor, so the art can
    /// be read pixel by pixel. The art is 8 pixels a tile; judging a
    /// surface's shape off a 1:1 PNG is reading a texture.
    #[arg(long, default_value_t = 1)]
    scale: usize,
}

#[derive(Args)]
struct TilesheetArgs {
    /// A MAME style romset directory holding the loose chips.
    #[arg(long)]
    roms: PathBuf,
    /// Where to write the PNG.
    #[arg(long)]
    out: PathBuf,
    /// Which decoded bank to draw. 1 is the playfield's.
    #[arg(long, default_value_t = 1)]
    bank: usize,
    /// How many tiles across.
    #[arg(long, default_value_t = 64)]
    across: usize,
}

#[derive(Args)]
struct RenderArgs {
    /// The level file to read.
    level: PathBuf,
    /// Where to write the PNG.
    #[arg(short, long)]
    out: PathBuf,
    #[arg(long, default_value_t = 640)]
    width: u32,
    #[arg(long, default_value_t = 480)]
    height: u32,
    /// Drop the cast shadows. They cost a second ray per hit and can
    /// bury a detail you are trying to see.
    #[arg(long)]
    no_shadows: bool,
    /// Draw flat surfaces instead of outlined diamonds and banded
    /// skirts, which is clearer for reading a shape than for judging
    /// whether it looks like the arcade art.
    #[arg(long)]
    no_pattern: bool,
    /// Fraction of full brightness on a surface facing away.
    #[arg(long)]
    ambient: Option<f64>,
    /// Where the light is, as `x,y,z` in world units. Its height
    /// above the horizon is what decides the contrast: at `0,0,1`
    /// flat ground is already fully lit and every slope can only be
    /// darker than it, which is the one thing the arcade's art never
    /// does.
    #[arg(long)]
    light: Option<String>,
    /// World units per height unit. The measured value is the
    /// default; raising it exaggerates relief for reading a trace.
    #[arg(long)]
    height_unit: Option<f64>,
    /// How far a rim drops before the render stops drawing it.
    #[arg(long)]
    skirt: Option<f64>,
    /// Cut `x,y,w,h` out of the finished image, so one stretch of
    /// course can be read without shrinking the whole course to fit.
    /// The render is unchanged: this crops what it produced.
    #[arg(long)]
    crop: Option<String>,
    /// Magnify the result by this whole number, nearest neighbor.
    #[arg(long, default_value_t = 1)]
    zoom: usize,
    /// Draw one cell this many pixels across instead of scaling the
    /// course to fill the image. 16 is the arcade's own cell, so a
    /// render at 16 can be diffed against the reference map.
    #[arg(long)]
    cell_pixels: Option<f64>,
    /// Rays a pixel, as the side of a square grid: 4 is Atari's 16.
    /// Lower it to draft, never to judge an edge against the arcade.
    #[arg(long)]
    samples: Option<u32>,
}

#[derive(Args)]
struct MapArgs {
    /// The level file to read.
    level: PathBuf,
}

#[derive(Args)]
struct StampsArgs {
    /// The level file to read.
    level: PathBuf,
    /// The decoded Atari images, holding marble_program.bin and
    /// slapstic.bin. Defaults to $SIS_ATARI_ASSETS.
    ///
    /// REQUIRED, AND NOT BECAUSE OF THE COMPARISON. The classifier
    /// needs Atari's difference table and the race's key table to
    /// answer at all, and neither is committed: atari-assets/ is
    /// gitignored and says so on every file.
    #[arg(long)]
    assets: Option<PathBuf>,
    /// Which race's tables to classify against, from 1.
    #[arg(long, default_value_t = 1)]
    race: usize,
    /// Print the derived codes, which is the `+$26` table this level
    /// implies.
    #[arg(long)]
    codes: bool,
    /// Draw the playfield to a PNG: one 16 by 8 diamond per cell, in
    /// the arcade's own layout, colored by which stamp the cell uses.
    #[arg(long)]
    map: Option<PathBuf>,
    /// Compare one row pair against a block of packed bytes read from
    /// a running board. Give the pair index; `--block` supplies the
    /// bytes and `level-editor stamps --addr` says where to read them.
    #[arg(long)]
    pair: Option<u32>,
    /// The 54 bytes of the pair's block, as hex. Spaces are ignored.
    #[arg(long)]
    block: Option<String>,
}

/// A stable color per stamp, so a repeated stamp reads as a repeat.
///
/// Void is the background rather than a color: a cell with no stamp is
/// not terrain, and giving it one would fill the holes the course is
/// supposed to have. The rest is a hash spread around the hue circle,
/// which is a legend nobody has to read: what matters in this picture
/// is which cells MATCH, not what any one of them is.
fn stamp_color(code: u16, road: classify::Road) -> [u8; 3] {
    if road == classify::Road::Void {
        return [10, 12, 18];
    }
    let h = u32::from(code).wrapping_mul(2_654_435_761) >> 8;
    let hue = (h % 360) as f64;
    let sat = 0.45 + f64::from((h >> 9) as u16 % 100) / 400.0;
    let val = 0.55 + f64::from((h >> 17) as u16 % 100) / 280.0;

    let c = val * sat;
    let hp = hue / 60.0;
    let x = c * (1.0 - (hp % 2.0 - 1.0).abs());
    let (r, g, b) = match hp as u32 {
        0 => (c, x, 0.0),
        1 => (x, c, 0.0),
        2 => (0.0, c, x),
        3 => (0.0, x, c),
        4 => (x, 0.0, c),
        _ => (c, 0.0, x),
    };
    let m = val - c;
    [
        ((r + m) * 255.0) as u8,
        ((g + m) * 255.0) as u8,
        ((b + m) * 255.0) as u8,
    ]
}

fn load(path: &Path) -> Result<Level, String> {
    level_editor_art::load_level(path)
}

/// How big the lattice is. Both commands print it, since it is the
/// first thing to check after an edit; the breakdown by kind comes
/// from `render::ascii`'s own legend under `map`, so only `render`
/// has to add it.
fn shape(level: &Level) -> String {
    format!(
        "{} rows, {} corners, {} cells",
        level.lattice().rows,
        level.corner_count(),
        level.cell_count()
    )
}

fn run() -> Result<(), String> {
    match Cli::parse().command {
        Command::Map(args) => {
            let level = load(&args.level)?;
            print!("{}", render::ascii(&level));
            println!("{}", shape(&level));
        }
        Command::Render(args) => {
            let level = load(&args.level)?;
            let mut options = raycast::Options {
                width: args.width,
                height: args.height,
                shadows: !args.no_shadows,
                pattern: !args.no_pattern,
                ..raycast::Options::default()
            };
            if let Some(a) = args.ambient {
                options.ambient = a;
            }
            if let Some(spec) = &args.light {
                let n: Vec<f64> = spec
                    .split(',')
                    .map(|p| p.trim().parse::<f64>())
                    .collect::<Result<_, _>>()
                    .map_err(|e| format!("--light wants x,y,z: {e}"))?;
                let [x, y, z] = n[..] else {
                    return Err(format!("--light wants three numbers, got {}", n.len()));
                };
                options.light = raycast::Vec3::new(x, y, z);
            }
            if let Some(u) = args.height_unit {
                options.height_unit = u;
            }
            options.cell_pixels = args.cell_pixels;
            if let Some(n) = args.samples {
                options.samples = n.max(1);
            }
            if let Some(s) = args.skirt {
                options.skirt = s;
            }

            let image = raycast::render(&level, &options);
            let (w, h, pixels) = crop_zoom(&image, args.crop.as_deref(), args.zoom)?;
            let bytes = png::rgb(w, h, &pixels);
            std::fs::write(&args.out, &bytes)
                .map_err(|e| format!("{}: {e}", args.out.display()))?;
            let counts = level.counts();
            println!(
                "{}: {} solid, {} edge, {} void",
                shape(&level),
                counts.solid,
                counts.edge,
                counts.void
            );
            println!("{}: {}x{}", args.out.display(), image.width, image.height);
        }
        Command::Stamps(args) => stamps(&args)?,
        Command::Tilesheet(args) => tilesheet(&args)?,
        Command::Tilemap(args) => tilemap(&args)?,
        Command::Sweep(args) => sweep(&args)?,
        Command::Parity(args) => parity(&args)?,
        Command::Decompose(args) => decompose(&args)?,
        Command::Template(args) => template(&args)?,
        Command::Downsample(args) => downsample(&args)?,
    }
    Ok(())
}

/// Derive the level's library and say how it sits against a race's own.
///
/// THE INTERESTING NUMBER IS `missing`. A code the race's table has not
/// got still searches to an index, so the hardware draws some other
/// tile and nothing reports it; that is the failure this command
/// exists to name.
fn stamps(args: &StampsArgs) -> Result<(), String> {
    let dir = match &args.assets {
        Some(d) => d.clone(),
        None => std::env::var_os(romdata::ASSETS_ENV)
            .map(PathBuf::from)
            .ok_or_else(|| {
                format!(
                    "no assets directory: pass --assets or set {}",
                    romdata::ASSETS_ENV
                )
            })?,
    };
    if args.race < 1 || args.race > romdata::LEVELS {
        return Err(format!(
            "race {} is not one of the {}",
            args.race,
            romdata::LEVELS
        ));
    }

    let level = load(&args.level)?;
    let assets = romdata::Assets::open(&dir).map_err(|e| e.to_string())?;
    let diffs = assets.difftab().map_err(|e| e.to_string())?;
    let rom = assets
        .level_tables(args.race - 1)
        .map_err(|e| e.to_string())?;
    let tables = classify::Tables::new(&diffs, &rom.keys).map_err(|e| e.to_string())?;

    let library = classify::library(&level, &rom.references, &tables)?;
    let missing = library.missing(&rom.search);
    let unused = library.unused(&rom.search);
    let roads = library.roads;

    println!("{}: {}", args.level.display(), shape(&level));
    println!(
        "roads: {} literal, {} void, {} flat, {} band, {} general",
        roads.literal, roads.void, roads.flat, roads.band, roads.general
    );
    println!("library: {} stamps", library.len());
    println!(
        "race {}'s table: {} entries, slapstic bank {}",
        args.race,
        rom.search.len(),
        rom.bank
    );
    println!(
        "  shared with it: {}",
        library.len().saturating_sub(missing.len())
    );
    println!("  needed and absent from it: {}", missing.len());
    for code in &missing {
        println!(
            "    ${code:04X}, wanted by {} cell(s)",
            library.demand[code]
        );
    }
    println!("  in it and never needed: {}", unused.len());
    if !unused.is_empty() {
        println!(
            "    {}",
            unused
                .iter()
                .map(|c| format!("${c:04X}"))
                .collect::<Vec<_>>()
                .join(" ")
        );
    }

    if args.codes {
        println!("codes:");
        for chunk in library.codes().chunks(8) {
            let line: Vec<String> = chunk.iter().map(|c| format!("${c:04X}")).collect();
            println!("  {}", line.join(" "));
        }
    }

    if let Some(path) = &args.map {
        let cells = classify::classes(&level, &rom.references, &tables)?;
        let (width, height, pixels) = draw_playfield(&cells);
        let bytes = png::rgb(width, height, &pixels);
        std::fs::write(path, &bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        println!("{}: {width}x{height}", path.display());
    }

    if let Some(pair) = args.pair {
        compare_pair(&level, &rom, &tables, pair, args.block.as_deref())?;
    }
    Ok(())
}

/// Our derived stamp indices for a row pair, against a board's.
///
/// THE WHOLE CHAIN IN ONE CHECK. Our side runs height field to class
/// code to search index; the board's side is the ten bits it actually
/// stored. They are computed from different things entirely, so
/// agreement is evidence and disagreement names the cell.
fn compare_pair(
    level: &Level,
    rom: &romdata::LevelTables,
    tables: &classify::Tables,
    pair: u32,
    block: Option<&str>,
) -> Result<(), String> {
    let lattice = level.lattice();
    let rows = [pair as i32 * 2, pair as i32 * 2 + 1];
    if rows[1] >= lattice.rows {
        return Err(format!(
            "pair {pair} is rows {} and {}, past the lattice's {}",
            rows[0], rows[1], lattice.rows
        ));
    }

    // Ours, in the lattice's order: the even row's cells then the
    // odd row's, which is 22 + 21 = the block's 43 fields.
    let mut ours: Vec<(level_editor_core::lattice::Cell, u16, usize, bool)> = Vec::new();
    for row in rows {
        for col in 0..lattice.row_width(row) {
            let cell = level_editor_core::lattice::Cell { row, col };
            let corners = level
                .cell_heights(cell)
                .map_err(|e| format!("cell (row {row}, col {col}): {e}"))?;
            let class = classify::classify(tables, rom.references[row as usize], corners);
            let (index, found) = classify::search(&rom.search, class.code);
            ours.push((cell, class.code, index, found));
        }
    }

    println!(
        "pair {pair} = rows {} and {}, {} cells, block at ${:06X}",
        rows[0],
        rows[1],
        ours.len(),
        playfield::block_addr(pair)
    );

    let Some(hex) = block else {
        println!("ours (index, code):");
        for chunk in ours.chunks(8) {
            let line: Vec<String> = chunk
                .iter()
                .map(|(_, code, i, f)| format!("{i:>3}{}/${code:04X}", if *f { ' ' } else { '?' }))
                .collect();
            println!("  {}", line.join(" "));
        }
        println!("pass --block with the bytes at that address to compare");
        return Ok(());
    };

    let bytes = parse_hex(hex)?;
    let live = playfield::unpack(&bytes)?;
    println!("board: {} fields", live.len());

    let mut agree = 0usize;
    let mut first_bad = None;
    for (k, &got) in live.iter().enumerate() {
        match ours.get(k) {
            Some((_, _, want, _)) if usize::from(got) == *want => agree += 1,
            Some((cell, code, want, _)) if first_bad.is_none() => {
                // Say what the board's index MEANS, not just what it
                // is: the table turns it back into a code, and that is
                // what names the stamp it drew instead.
                let theirs = rom
                    .search
                    .get(usize::from(got))
                    .map_or("past the table".to_string(), |c| format!("${c:04X}"));
                first_bad = Some(format!(
                    "field {k} (row {}, col {}): board {got} = {theirs}, ours {want} for ${code:04X}",
                    cell.row, cell.col
                ));
            }
            Some(_) | None => {}
        }
    }
    println!("agreed on {agree} of {} fields", ours.len().min(live.len()));
    if let Some(bad) = first_bad {
        println!("first disagreement: {bad}");
        println!(
            "board: {}",
            live.iter()
                .map(|v| v.to_string())
                .collect::<Vec<_>>()
                .join(" ")
        );
        println!(
            "ours:  {}",
            ours.iter()
                .map(|(_, _, i, _)| i.to_string())
                .collect::<Vec<_>>()
                .join(" ")
        );
    }
    Ok(())
}

/// Hex bytes, spaces and newlines ignored.
fn parse_hex(text: &str) -> Result<Vec<u8>, String> {
    let digits: String = text.chars().filter(|c| !c.is_whitespace()).collect();
    if !digits.len().is_multiple_of(2) {
        return Err(format!("{} hex digits is not whole bytes", digits.len()));
    }
    (0..digits.len())
        .step_by(2)
        .map(|i| {
            u8::from_str_radix(&digits[i..i + 2], 16)
                .map_err(|e| format!("{:?}: {e}", &digits[i..i + 2]))
        })
        .collect()
}

/// One diamond per cell, in the hardware's layout.
///
/// THIS IS THE PLAYFIELD AND NOT A RENDER OF IT. The pixels a stamp
/// draws live in the graphics ROMs, which nothing here reads; what this
/// shows is the DATA, one color per stamp, laid out where the hardware
/// puts each cell. So terrain that repeats has to come out the same
/// color in each copy, and the course's shape has to appear without
/// anything here knowing its shape.
fn draw_playfield(
    cells: &[(level_editor_core::lattice::Cell, classify::Class)],
) -> (u32, u32, Vec<u8>) {
    const MARGIN: i32 = 8;
    let xs: Vec<(i32, i32)> = cells
        .iter()
        .map(|(c, _)| classify::cell_pixel(*c))
        .collect();
    let min_x = xs.iter().map(|p| p.0).min().unwrap_or(0) - 8 - MARGIN;
    let min_y = xs.iter().map(|p| p.1).min().unwrap_or(0) - 4 - MARGIN;
    let max_x = xs.iter().map(|p| p.0).max().unwrap_or(0) + 8 + MARGIN;
    let max_y = xs.iter().map(|p| p.1).max().unwrap_or(0) + 4 + MARGIN;

    let width = (max_x - min_x) as u32;
    let height = (max_y - min_y) as u32;
    let mut pixels = vec![0u8; width as usize * height as usize * 3];
    for p in pixels.chunks_mut(3) {
        p.copy_from_slice(&[6, 7, 11]);
    }

    for ((cell, class), (px, py)) in cells.iter().zip(xs) {
        let _ = cell;
        let color = stamp_color(class.code, class.road);
        // A 2:1 diamond: half the width falls away by two for every row
        // off the middle, which is what makes neighbors tile without a
        // gap or an overlap.
        for dy in -4i32..=4 {
            let half = 8 - dy.abs() * 2;
            if half <= 0 {
                continue;
            }
            let y = py + dy - min_y;
            if y < 0 || y >= height as i32 {
                continue;
            }
            for dx in -half..half {
                let x = px + dx - min_x;
                if x < 0 || x >= width as i32 {
                    continue;
                }
                let at = (y as usize * width as usize + x as usize) * 3;
                pixels[at..at + 3].copy_from_slice(&color);
            }
        }
    }
    (width, height, pixels)
}

fn main() -> ExitCode {
    match run() {
        Ok(()) => ExitCode::SUCCESS,
        Err(message) => {
            eprintln!("{message}");
            ExitCode::FAILURE
        }
    }
}

/// Draw a bank's tiles as a sheet, pen by pen.
///
/// NO PALETTE, ON PURPOSE. A playfield tile's colors come from RAM the
/// game writes per scene, so a sheet drawn offline has none; the pen
/// INDEX is what the chips hold, and drawing it as a gray says what
/// they say and nothing more. Pen 0 stays black because on the
/// playfield it is a background color rather than transparency.
fn tilesheet(args: &TilesheetArgs) -> Result<(), String> {
    let gfx = tiles::build(&args.roms)?;
    let bank = gfx
        .banks
        .get(args.bank)
        .ok_or_else(|| format!("bank {} of {}", args.bank, gfx.banks.len() - 1))?;

    let count = tiles::TILES_PER_BANK;
    let across = args.across.max(1);
    let down = count.div_ceil(across);
    let width = (across * tiles::TILE_W) as u32;
    let height = (down * tiles::TILE_H) as u32;
    let mut pixels = vec![0u8; width as usize * height as usize * 3];

    let top = u32::from((1u16 << bank.bpp) - 1);
    for tile in 0..count {
        let (cx, cy) = (tile % across, tile / across);
        for y in 0..tiles::TILE_H {
            for (x, &pen) in bank.row(tile, y).iter().enumerate() {
                let g = (u32::from(pen) * 255 / top) as u8;
                let px = cx * tiles::TILE_W + x;
                let py = cy * tiles::TILE_H + y;
                let at = (py * width as usize + px) * 3;
                pixels[at..at + 3].copy_from_slice(&[g, g, g]);
            }
        }
    }

    // How much art is really in the bank, as against how much room
    // the bank has. A bank is a fixed 1024 slots whether Atari filled
    // them or not, so the slot count says nothing about the size of
    // the library a level decomposes onto; the distinct non-blank
    // patterns do, and that is the figure our own tile vocabulary has
    // to be measured against.
    let mut distinct = std::collections::HashSet::new();
    let mut blank = 0usize;
    for tile in 0..count {
        let art: Vec<u8> = (0..tiles::TILE_H)
            .flat_map(|y| bank.row(tile, y).to_vec())
            .collect();
        if art.iter().all(|&p| p == art[0]) {
            blank += 1;
            continue;
        }
        distinct.insert(art);
    }

    let bytes = png::rgb(width, height, &pixels);
    std::fs::write(&args.out, &bytes).map_err(|e| format!("{}: {e}", args.out.display()))?;
    println!(
        "{}: {width}x{height}, {count} tiles of bank {} at {}bpp",
        args.out.display(),
        args.bank,
        bank.bpp
    );
    println!(
        "{} distinct patterns, {blank} flat, {} slots unused by either",
        distinct.len(),
        count - blank - distinct.len()
    );
    Ok(())
}

/// Draw a board's playfield tilemap with the cartridge's own art.
///
/// THE WHOLE PIXEL PATH IN ONE COMMAND: the chips give the pens, the
/// PROM says which bank and which palette color a word selects, the
/// palette turns a pen into a color, and the tilemap says which word
/// goes where. If this matches a screenshot, every one of those is
/// right; if it does not, the one that is wrong is usually obvious
/// from HOW it is wrong.
fn tilemap(args: &TilemapArgs) -> Result<(), String> {
    let gfx = tiles::build(&args.roms)?;
    let dump =
        std::fs::read_to_string(&args.dump).map_err(|e| format!("{}: {e}", args.dump.display()))?;
    let bytes = playfield::parse_hexdump(&dump)?;

    let row_bytes = playfield::PAIR_STRIDE as usize;
    let rows = bytes.len() / row_bytes;
    if rows == 0 {
        return Err(format!(
            "{} bytes is under one ${row_bytes:X} byte row",
            bytes.len()
        ));
    }

    let palette = match &args.palette {
        Some(path) => {
            let text =
                std::fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
            let raw = playfield::parse_hexdump(&text)?;
            let base = parse_num(&args.palette_base)?;
            let mut pal = vec![0u16; 0x400];
            for (i, w) in raw.as_chunks::<2>().0.iter().enumerate() {
                let at = base + i;
                if at < pal.len() {
                    pal[at] = u16::from_be_bytes(*w);
                }
            }
            Some(pal)
        }
        None => None,
    };

    let width = (playfield::TILES_PER_ROW * tiles::TILE_W) as u32;
    let height = (rows * tiles::TILE_H) as u32;
    let mut pixels = vec![0u8; width as usize * height as usize * 3];

    let mut blanks = 0usize;
    for r in 0..rows {
        let row = &bytes[r * row_bytes..(r + 1) * row_bytes];
        for (c, &word) in playfield::row_tiles(row)?.iter().enumerate() {
            let sel = gfx.select(word, args.tile_bank);
            let Some(bank) = gfx.banks.get(sel.bank) else {
                blanks += 1;
                continue;
            };
            for y in 0..tiles::TILE_H {
                let line = bank.row(sel.code, y);
                for x in 0..tiles::TILE_W {
                    // Bit 15 mirrors the tile, so the source column
                    // runs backwards without moving the destination.
                    let pen = line[if sel.hflip { 7 - x } else { x }];
                    let rgb = match &palette {
                        Some(pal) => tiles::irgb4444(pal[(sel.pal_base + pen as usize) & 0x3FF]),
                        None => {
                            let g = (u32::from(pen) * 255 / 31) as u8;
                            [g, g, g]
                        }
                    };
                    let px = c * tiles::TILE_W + x;
                    let py = r * tiles::TILE_H + y;
                    let at = (py * width as usize + px) * 3;
                    pixels[at..at + 3].copy_from_slice(&rgb);
                }
            }
        }
    }

    let k = args.scale.max(1);
    let (width, height, pixels) = if k == 1 {
        (width, height, pixels)
    } else {
        let (w2, h2) = (width * k as u32, height * k as u32);
        let mut big = vec![0u8; w2 as usize * h2 as usize * 3];
        for y in 0..h2 as usize {
            for x in 0..w2 as usize {
                let src = ((y / k) * width as usize + (x / k)) * 3;
                let dst = (y * w2 as usize + x) * 3;
                big[dst..dst + 3].copy_from_slice(&pixels[src..src + 3]);
            }
        }
        (w2, h2, big)
    };

    let out = png::rgb(width, height, &pixels);
    std::fs::write(&args.out, &out).map_err(|e| format!("{}: {e}", args.out.display()))?;
    println!(
        "{}: {width}x{height}, {rows} rows of {} tiles{}",
        args.out.display(),
        playfield::TILES_PER_ROW,
        if blanks > 0 {
            format!(", {blanks} unmapped")
        } else {
            String::new()
        }
    );
    Ok(())
}

/// A decimal or `0x`/`$` prefixed number.
fn parse_num(text: &str) -> Result<usize, String> {
    let t = text.trim();
    let (digits, radix) = match t.strip_prefix("0x").or_else(|| t.strip_prefix('$')) {
        Some(d) => (d, 16),
        None => (t, 10),
    };
    usize::from_str_radix(digits, radix).map_err(|e| format!("{text:?}: {e}"))
}

/// Compare a level against a board's terrain store, row by row.
fn sweep(args: &SweepArgs) -> Result<(), String> {
    let dir = match &args.assets {
        Some(d) => d.clone(),
        None => std::env::var_os(romdata::ASSETS_ENV)
            .map(PathBuf::from)
            .ok_or_else(|| {
                format!(
                    "no assets directory: pass --assets or set {}",
                    romdata::ASSETS_ENV
                )
            })?,
    };

    let mut level = load(&args.level)?;
    let assets = romdata::Assets::open(&dir).map_err(|e| e.to_string())?;
    let diffs = assets.difftab().map_err(|e| e.to_string())?;
    let rom = assets
        .level_tables(args.race - 1)
        .map_err(|e| e.to_string())?;
    let tables = classify::Tables::new(&diffs, &rom.keys).map_err(|e| e.to_string())?;

    let text =
        std::fs::read_to_string(&args.dump).map_err(|e| format!("{}: {e}", args.dump.display()))?;
    let dump = playfield::Dump::parse(&text)?;
    println!("dump: {} bytes", dump.len());

    // LEARN BEFORE CHANGING ANYTHING. The vocabulary has to come from
    // the level as it stands, since correcting cells as we go would
    // feed corrected quadruples back in and make the map depend on the
    // order the sweep happened to visit rows.
    let vocab = rebuild::Vocabulary::learn(&level, &rom.references, &tables)?;
    println!("vocabulary: {} codes", vocab.len());
    if !vocab.conflicts.is_empty() {
        println!(
            "  {} code(s) whose cells disagree on a quadruple: {}",
            vocab.conflicts.len(),
            vocab
                .conflicts
                .iter()
                .map(|c| format!("${c:04X}"))
                .collect::<Vec<_>>()
                .join(" ")
        );
    }

    let out = rebuild::sweep(
        &mut level,
        &rom.references,
        &tables,
        &rom.search,
        &dump,
        &vocab,
        args.out.is_some(),
    )?;

    println!(
        "swept {} pairs, {} cells: {} agreed, {} differ",
        out.pairs,
        out.cells,
        out.agreed,
        out.disagreements.len()
    );
    if !out.missing.is_empty() {
        println!(
            "  {} pair(s) absent from the dump and NOT swept: {}",
            out.missing.len(),
            out.missing
                .iter()
                .map(|p| p.to_string())
                .collect::<Vec<_>>()
                .join(" ")
        );
    }

    let unfixable = out.disagreements.iter().filter(|d| !d.fixed).count();
    if unfixable > 0 {
        println!("  {unfixable} of them want a code this level never produces");
    }
    for d in out.disagreements.iter().take(args.list) {
        println!(
            "  row {:>3} col {:>2}: board {:>3} (${:04X}), ours {:>3} (${:04X}){}",
            d.cell.row,
            d.cell.col,
            d.theirs,
            d.their_code,
            d.ours,
            d.our_code,
            if d.fixed { "" } else { "  [no heights]" }
        );
    }
    if out.disagreements.len() > args.list {
        println!("  ... {} more", out.disagreements.len() - args.list);
    }

    if let Some(path) = &args.out {
        let text = format::write(&level);
        std::fs::write(path, &text).map_err(|e| format!("{}: {e}", path.display()))?;
        println!("wrote {}", path.display());
    }
    Ok(())
}

/// Cut a window out of a finished render and magnify it.
///
/// AFTER THE RENDER, NEVER INSTEAD OF IT. The caster frames the scene
/// by its own extent, so narrowing what it draws would move the
/// camera and change the picture being judged. This takes the pixels
/// it produced, which is what makes a crop comparable to the whole.
fn crop_zoom(
    image: &raycast::Image,
    crop: Option<&str>,
    zoom: usize,
) -> Result<(u32, u32, Vec<u8>), String> {
    let (x0, y0, w, h) = match crop {
        None => (0u32, 0u32, image.width, image.height),
        Some(spec) => {
            let n: Vec<u32> = spec
                .split(',')
                .map(|p| p.trim().parse::<u32>().map_err(|e| format!("{p:?}: {e}")))
                .collect::<Result<_, _>>()?;
            let [x, y, w, h] = n.as_slice() else {
                return Err(format!("--crop wants x,y,w,h, got {spec:?}"));
            };
            if x + w > image.width || y + h > image.height {
                return Err(format!(
                    "crop {x},{y},{w},{h} runs outside the {}x{} render",
                    image.width, image.height
                ));
            }
            (*x, *y, *w, *h)
        }
    };

    let k = zoom.max(1);
    let (ow, oh) = (w * k as u32, h * k as u32);
    let mut out = vec![0u8; ow as usize * oh as usize * 3];
    for y in 0..oh as usize {
        for x in 0..ow as usize {
            let sx = x0 as usize + x / k;
            let sy = y0 as usize + y / k;
            let src = (sy * image.width as usize + sx) * 3;
            let dst = (y * ow as usize + x) * 3;
            out[dst..dst + 3].copy_from_slice(&image.pixels[src..src + 3]);
        }
    }
    Ok((ow, oh, out))
}

/// Cut a render into 8x8 tiles and count the distinct ones.
///
/// THE QUESTION THE WHOLE DECOMPOSITION TURNS ON, and the one worth
/// asking even though the published art was touched up by hand and so
/// can never be matched pixel for pixel. Atari shipped a level as a
/// tilemap plus a library of stamps, so whatever their renderer put
/// out had to collapse into a few hundred distinct 8x8 blocks. Ours
/// collapses only as far as its shading lets it: a continuous gray
/// gives two cells of the same shape different pixels, they count as
/// different stamps, and the library blows up.
///
/// So the figure to read is drawn tiles over distinct ones, which is
/// the compression a tilemap would get.
///
/// THE BUDGET IS THE CARTRIDGE'S TILE BANK, NOT THE SEARCH TABLE. A
/// level's +$26 table has 152 entries and it is tempting to read that
/// as the library, but it maps a cell's classification code to a word
/// index and is not art at all. The art is the playfield bank, which
/// `tilesheet` counts at 4024 distinct patterns in 4096 slots for the
/// whole game. Anything we produce under a few thousand fits.
fn decompose(args: &DecomposeArgs) -> Result<(), String> {
    let level = load(&args.level)?;
    let options = raycast::Options {
        width: args.width,
        height: args.height,
        cell_pixels: Some(ARCADE_CELL_PIXELS),
        samples: args.samples.max(1),
        shadows: !args.no_shadows,
        pattern: !args.no_pattern,
        ..Default::default()
    };
    let image = raycast::render(&level, &options);

    let quantize = |v: u8| -> u8 {
        match args.levels {
            0 | 1 => v,
            n => {
                let step = 255.0 / f64::from(n - 1);
                ((f64::from(v) / step).round() * step) as u8
            }
        }
    };

    // Quantized, so a sky tile still reads as sky once the shades are
    // rounded; taking it raw made every tile differ from the sky and
    // reported no empty ones at all.
    let bg: [u8; 3] = [
        quantize(image.pixels[0]),
        quantize(image.pixels[1]),
        quantize(image.pixels[2]),
    ];
    let w = image.width as usize;

    // SWEEP THE CUT'S PHASE. A lattice row is 4 pixels tall against an
    // 8 pixel tile and a column is 16 wide, so the course's art repeats
    // on a 16x8 block. Cut that block anywhere but on its own corner
    // and one piece of geometry lands at several offsets, each a stamp
    // of its own. Where the course sits in the frame is our arbitrary
    // choice, so the phase has to be found rather than assumed.
    let cut = |ox: usize, oy: usize| {
        let mut seen: std::collections::HashMap<Vec<u8>, usize> = std::collections::HashMap::new();
        let (mut drawn, mut blank) = (0usize, 0usize);
        for ty in 0..(image.height as usize - oy) / 8 {
            for tx in 0..(w - ox) / 8 {
                let mut tile = Vec::with_capacity(8 * 8 * 3);
                for y in 0..8 {
                    for x in 0..8 {
                        let p = &image.pixels[((oy + ty * 8 + y) * w + ox + tx * 8 + x) * 3..][..3];
                        tile.extend([quantize(p[0]), quantize(p[1]), quantize(p[2])]);
                    }
                }
                // A tile of nothing but sky is not course, and counting
                // it would flatter the ratio: a level has plenty of it.
                if tile.chunks(3).all(|p| p == bg) {
                    blank += 1;
                    continue;
                }
                drawn += 1;
                *seen.entry(tile).or_insert(0) += 1;
            }
        }
        (drawn, blank, seen)
    };

    let mut best = (usize::MAX, 0usize, 0usize);
    for oy in 0..8 {
        for ox in 0..8 {
            let (_, _, seen) = cut(ox, oy);
            if seen.len() < best.0 {
                best = (seen.len(), ox, oy);
            }
        }
    }
    let (ox, oy) = (best.1, best.2);
    let (drawn, blank, seen) = cut(ox, oy);

    let distinct = seen.len();
    println!("best phase of 64: cut from ({ox}, {oy})");
    println!(
        "{} rays a pixel, {} shades a channel",
        options.samples * options.samples,
        if args.levels == 0 {
            "all 256".to_string()
        } else {
            args.levels.to_string()
        }
    );
    println!("{drawn} tiles drawn, {blank} empty, {distinct} distinct");
    if distinct > 0 {
        println!(
            "{:.2} drawn tiles a stamp (the cartridge's bank holds 4024)",
            drawn as f64 / distinct as f64
        );
        let mut repeats: Vec<usize> = seen.into_values().collect();
        repeats.sort_unstable_by(|a, b| b.cmp(a));
        let once = repeats.iter().filter(|n| **n == 1).count();
        println!(
            "{once} stamps used once ({:.0}%), most used {} times",
            100.0 * once as f64 / distinct as f64,
            repeats[0]
        );
    }
    Ok(())
}

/// Render a level at arcade scale and diff its silhouette against the
/// reference map.
fn parity(args: &ParityArgs) -> Result<(), String> {
    let level = load(&args.level)?;

    let mut options = raycast::Options {
        width: args.width,
        height: args.height,
        ..Default::default()
    };
    // THE WHOLE POINT OF THE COMPARISON. Scaled to fit, a render is at
    // whatever size the course's own extent implies, and agreeing with
    // the reference would then say nothing about scale.
    options.cell_pixels = Some(ARCADE_CELL_PIXELS);
    // The silhouette is a shape, and a cast shadow is not part of it.
    options.shadows = false;
    if args.transfer {
        options.samples = 1;
        // BUT THE SHADING IS, and Atari's render has cast shadows in
        // it: Cerny's postmortem says so and the art shows them. With
        // ours off, every facet the arcade shadowed would pair its
        // dark pen against our lit shade and smear the mapping.
        options.shadows = true;
    }
    let image = raycast::render(&level, &options);

    let (rw, rh, reference) = read_png(&args.reference)?;
    let refs = parity::Silhouette::new(rw, rh, |x, y| {
        let p = &reference[(y * rw + x) * 3..][..3];
        let (r, g, b) = (i32::from(p[0]), i32::from(p[1]), i32::from(p[2]));
        // THE SURROUND IS EXACTLY BLACK, and nothing dimmer counts.
        //
        // This read `max(r,g,b) < 40`, which looks safe and is not:
        // the panel's 45 pens include a gray ramp running 21, 24, 30,
        // 33, 42 and up, and those bottom shades are SHADOWED TERRAIN.
        // Treating them as background let the flood fill eat every
        // shadow that touched an edge, and a shadowed wall stripe runs
        // the full height of the wall down to the surround, so it was
        // eaten from the bottom up: no area to speak of and an immense
        // perimeter, which is what wrecked the outline measure.
        //
        // Plus the blue the panel is bordered and captioned in.
        let blue = b > 80 && b > r + 40 && b > g + 40;
        (r | g | b) == 0 || blue
    });

    let ow = image.width as usize;
    let bg = [image.pixels[0], image.pixels[1], image.pixels[2]];
    let ours = parity::Silhouette::new(ow, image.height as usize, |x, y| {
        let p = &image.pixels[(y * ow + x) * 3..][..3];
        let d: i32 = (0..3)
            .map(|i| (i32::from(p[i]) - i32::from(bg[i])).abs())
            .sum();
        d <= 12
    });

    println!("reference: {} px in {rw}x{rh}", refs.count());
    println!("ours:      {} px in {}x{}", ours.count(), ow, image.height);

    // ALIGN ON THE UPPER THREE QUARTERS, SCORE THE WHOLE THING. Down
    // at the bottom the reference is trimmed flat and our walls run
    // off the frame, so one picture has course and the other has
    // nothing for reasons about cropping rather than about the
    // course. Letting that vote dragged the match 50 rows down.
    let band = rh * 3 / 4;
    let Some(upper) = parity::fit_rows(&refs, &ours, 0, band) else {
        return Err("one of the two pictures has no course in it".into());
    };
    println!(
        "aligned on rows 0..{band}: IoU {:.4} at dx {}, dy {}",
        upper.iou, upper.dx, upper.dy
    );
    let at = parity::score(&refs, &ours, upper.dx, upper.dy);
    println!(
        "IoU {:.4} at dx {}, dy {}: both {}, reference only {}, ours only {}",
        at.iou, at.dx, at.dy, at.both, at.reference_only, at.ours_only
    );

    let bands = parity::bands(&refs, &ours, &at);
    let worst = bands.iter().copied().fold(f64::MAX, f64::min);
    println!(
        "bands (top to bottom): {}",
        bands
            .iter()
            .map(|b| format!("{b:.3}"))
            .collect::<Vec<_>>()
            .join(" ")
    );
    println!("worst band: {worst:.4}");

    if args.transfer {
        let t = parity::transfer(&reference, &image.pixels, ow, &refs, &ours, &at);
        println!("transfer, over {} paired terrain pixels:", t.paired);
        for (shade, pens) in &t.rows {
            let total: usize = pens.iter().map(|(_, n)| n).sum();
            let top: Vec<String> = pens
                .iter()
                .take(4)
                .map(|(p, n)| format!("{}({})", p[0], n))
                .collect();
            println!(
                "  ours {shade:>3}: {total:>6} px over {:>2} pens -> {}",
                pens.len(),
                top.join(" ")
            );
        }
    }

    if let Some(path) = &args.overlay {
        let pixels = parity::overlay(&refs, &ours, &at);
        let bytes = png::rgb(rw as u32, rh as u32, &pixels);
        std::fs::write(path, &bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        println!("wrote {}", path.display());
    }

    // THE FLOOR IS ON THE WORST BAND, not on the whole picture: see
    // parity::bands for why area overlap of one near solid mass with
    // another cannot gate this, and why an outline score, which would
    // be the usual answer, is not available on this reference.
    if let Some(floor) = args.floor
        && worst < floor
    {
        return Err(format!(
            "worst band {worst:.4} is below the floor of {floor}"
        ));
    }
    Ok(())
}

/// Decode a PNG to 8-bit RGB.
fn read_png(path: &Path) -> Result<(usize, usize, Vec<u8>), String> {
    let file = std::fs::File::open(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut decoder = ::png::Decoder::new(std::io::BufReader::new(file));
    // The reference map is palette indexed, which is what a stitched
    // arcade panel naturally is. EXPAND turns a palette into real RGB
    // so the silhouette rule reads pens rather than indices.
    decoder.set_transformations(::png::Transformations::EXPAND | ::png::Transformations::STRIP_16);
    let mut reader = decoder
        .read_info()
        .map_err(|e| format!("{}: {e}", path.display()))?;
    let mut buf = vec![0u8; reader.output_buffer_size().unwrap_or(0)];
    let info = reader
        .next_frame(&mut buf)
        .map_err(|e| format!("{}: {e}", path.display()))?;
    let (w, h) = (info.width as usize, info.height as usize);
    let n = match info.color_type {
        ::png::ColorType::Rgb => 3,
        ::png::ColorType::Rgba => 4,
        ::png::ColorType::Grayscale => 1,
        other => {
            return Err(format!(
                "{}: unsupported color type {other:?}",
                path.display()
            ));
        }
    };
    if info.bit_depth != ::png::BitDepth::Eight {
        return Err(format!("{}: want 8 bits a channel", path.display()));
    }
    let mut out = vec![0u8; w * h * 3];
    for i in 0..w * h {
        let p = &buf[i * n..][..n];
        let rgb = if n == 1 {
            [p[0]; 3]
        } else {
            [p[0], p[1], p[2]]
        };
        out[i * 3..i * 3 + 3].copy_from_slice(&rgb);
    }
    Ok((w, h, out))
}
