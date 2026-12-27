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
