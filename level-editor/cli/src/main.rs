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

use clap::{Args, Parser, Subcommand};
use level_editor_core::level::Level;
use level_editor_core::{format, png, raycast, render};
use level_editor_stamp::{classify, romdata};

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
    /// World units per height unit. The measured value is the
    /// default; raising it exaggerates relief for reading a trace.
    #[arg(long)]
    height_unit: Option<f64>,
    /// How far a rim drops before the render stops drawing it.
    #[arg(long)]
    skirt: Option<f64>,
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
}

fn load(path: &Path) -> Result<Level, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    format::parse(&text).map_err(|e| format!("{}: {e}", path.display()))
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
            if let Some(u) = args.height_unit {
                options.height_unit = u;
            }
            if let Some(s) = args.skirt {
                options.skirt = s;
            }

            let image = raycast::render(&level, &options);
            let bytes = png::rgb(image.width, image.height, &image.pixels);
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
    Ok(())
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
