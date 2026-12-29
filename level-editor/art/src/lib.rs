//! Loading a decal's art off disk.
//!
//! A CRATE OF ITS OWN BECAUSE OF WHERE THE DECODER CANNOT GO. `core`
//! promises no dependencies, and a PNG written by a real encoder needs
//! real inflate, so the decode has to sit outside it. Both the CLI and
//! the MCP server load levels, and a level that paints needs its art,
//! so it cannot sit inside either of those either.
//!
//! WHAT A SOURCE NAME MEANS IS DECIDED HERE and nowhere else. The
//! level file writes a name, `core` carries it without reading it, and
//! this crate is the one place that turns it into bytes. A second art
//! format is then a branch in `load`: the level format does not change,
//! `core` does not change, and nothing else learns a file extension.

pub mod sign;
pub mod template;

use std::path::Path;

use level_editor_core::decal::Art;

/// Read art from a file, choosing the decoder by extension.
///
/// PNG ONLY FOR NOW. SVG is the obvious second, and the reason it is
/// not here is worth writing down rather than rediscovering: the
/// output resolution is fixed by the hardware at 16 pixels across a
/// cell, so vector art's resolution independence buys nothing the
/// renderer can spend. What it would buy is clean shearing under the
/// isometric projection, and the caster already absorbs that by
/// sampling 16 rays a pixel. That leaves a rasterizer's whole
/// dependency tree against a benefit the supersampling already pays
/// for, which is why this waits for a decal that actually wants it.
pub fn load(path: &Path) -> Result<Art, String> {
    match path
        .extension()
        .and_then(|e| e.to_str())
        .map(str::to_ascii_lowercase)
        .as_deref()
    {
        Some("png") => load_png(path),
        Some(other) => Err(format!(
            "{}: art in `{other}` is not read here; this loads png",
            path.display()
        )),
        None => Err(format!(
            "{}: art needs an extension to say what it is",
            path.display()
        )),
    }
}

/// A PNG as straight RGBA, whatever it was stored as.
fn load_png(path: &Path) -> Result<Art, String> {
    let file = std::fs::File::open(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut decoder = png::Decoder::new(std::io::BufReader::new(file));
    // EXPAND turns a palette into real channels and a tRNS chunk into
    // real alpha, which matters here and not for the reference map: art
    // drawn in a paint program is usually palette indexed with one
    // index clear, and without this that index would arrive opaque.
    decoder.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16);
    let mut reader = decoder
        .read_info()
        .map_err(|e| format!("{}: {e}", path.display()))?;
    let mut buf = vec![0u8; reader.output_buffer_size().unwrap_or(0)];
    let info = reader
        .next_frame(&mut buf)
        .map_err(|e| format!("{}: {e}", path.display()))?;
    if info.bit_depth != png::BitDepth::Eight {
        return Err(format!("{}: want 8 bits a channel", path.display()));
    }
    let n = match info.color_type {
        png::ColorType::Grayscale => 1,
        png::ColorType::GrayscaleAlpha => 2,
        png::ColorType::Rgb => 3,
        png::ColorType::Rgba => 4,
        other => {
            return Err(format!(
                "{}: unsupported color type {other:?}",
                path.display()
            ));
        }
    };

    let (w, h) = (info.width as usize, info.height as usize);
    let mut out = vec![0u8; w * h * 4];
    for i in 0..w * h {
        let p = &buf[i * n..][..n];
        let rgba = match n {
            1 => [p[0], p[0], p[0], 255],
            2 => [p[0], p[0], p[0], p[1]],
            3 => [p[0], p[1], p[2], 255],
            _ => [p[0], p[1], p[2], p[3]],
        };
        out[i * 4..i * 4 + 4].copy_from_slice(&rgba);
    }
    Art::new(info.width, info.height, out).map_err(|e| format!("{}: {e}", path.display()))
}

/// Read a level, loading each decal's art from beside the level file.
///
/// RESOLVED AGAINST THE LEVEL, NOT THE WORKING DIRECTORY. A level file
/// and its art travel together and get committed together, so a name
/// in the file is a name in the file's own directory. Resolving
/// against the process's directory would make the same level load or
/// fail depending on where it was run from.
pub fn load_level(path: &Path) -> Result<level_editor_core::level::Level, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let beside = path.parent().unwrap_or(Path::new(".")).to_path_buf();
    level_editor_core::format::parse_with_art(&text, |source| load(&beside.join(source)))
        .map_err(|e| format!("{}: {e}", path.display()))
}

/// Write art out as a PNG, for a generated sign.
///
/// RGBA STRAIGHT THROUGH, no palette and no color type guessing. The
/// file this writes is read back by `load` and compared against the
/// code that drew it, so anything clever here would only be something
/// that check has to undo.
pub fn save(art: &Art, path: &Path) -> Result<(), String> {
    let file = std::fs::File::create(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let mut encoder = png::Encoder::new(std::io::BufWriter::new(file), art.width(), art.height());
    encoder.set_color(png::ColorType::Rgba);
    encoder.set_depth(png::BitDepth::Eight);
    encoder
        .write_header()
        .and_then(|mut w| w.write_image_data(art.pixels()))
        .map_err(|e| format!("{}: {e}", path.display()))
}
