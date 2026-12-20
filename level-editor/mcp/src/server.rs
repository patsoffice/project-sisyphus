//! The MCP surface: tool schemas, descriptions, and the hop to core.
//!
//! Every tool is a synchronous call into `level_editor_core`, so this
//! crate holds the protocol and nothing else. The level under edit is
//! shared state behind a mutex, because the handler is cloned per
//! request while the level is one thing.

use std::sync::{Arc, Mutex};

use base64::Engine as _;
use level_editor_core::format;
use level_editor_core::lattice::{self, Cell, Corner};
use level_editor_core::level::Level;
use level_editor_core::{png, raycast, render};
use rmcp::handler::server::router::tool::ToolRouter;
use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock, ServerCapabilities, ServerConfig};
use rmcp::{ErrorData, ServerHandler, tool, tool_handler, tool_router};
use schemars::JsonSchema;
use serde::{Deserialize, Serialize};

const INSTRUCTIONS: &str = "\
Author a Marble Madness level height field, headless. A level is a lattice of rows; a row \
holds 22 cells, 21 on an odd row. Heights live on the CORNERS, not the cells: a cell's \
four words are its four corners, shared with its neighbors, so setting one corner moves \
every cell that uses it. That sharing is the format's own, and it is what lets overlapping \
strips build one continuous surface. ZERO MEANS VOID, not ground: a level is platforms \
over emptiness, new_level starts entirely void, and the author adds what exists. Start \
with new_level {rows}, then lattice_info for the shape. Corners are named (row, k) and \
cells (row, col); cell_at reports a cell's four heights in word order, +$0 +$2 +$4 +$6, \
which is south, west, north, east on screen.";

/// Level 1's own height, the header's +$18, as a default worth having.
const DEFAULT_ROWS: i32 = 0xA0;

const WORD_NAMES: [&str; 4] = ["+$0 south", "+$2 west", "+$4 north", "+$6 east"];

/// How many edits `undo` can walk back.
///
/// A bounded stack rather than one step, because poking at a level is
/// exploratory and a single step is rarely where the mistake was. A
/// 160-row level is about 7KB of heights, so the cap costs little.
const HISTORY: usize = 32;

/// The MCP server. One level under edit, and what it looked like
/// before the last few changes.
#[derive(Clone)]
pub struct LevelServer {
    level: Arc<Mutex<Level>>,
    history: Arc<Mutex<Vec<Level>>>,
    tool_router: ToolRouter<Self>,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct NewLevelArgs {
    /// Rows in the level, the header's +$18. Level 1 is 160.
    pub rows: i32,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct CellArgs {
    pub row: i32,
    pub col: i32,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct CornerHeight {
    pub row: i32,
    pub k: i32,
    pub height: i16,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct SetHeightsArgs {
    /// Corners to write, each as row, k and height. Zero is void.
    pub corners: Vec<CornerHeight>,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct GetHeightsArgs {
    /// First corner row to report. The lowest is -1, since corner rows
    /// overhang the cells by one at each end.
    pub from_row: i32,
    /// How many corner rows to report.
    pub rows: i32,
}

#[derive(Serialize)]
struct LatticeInfo {
    rows: i32,
    columns: i32,
    cells: usize,
    corners: usize,
    /// THREE COUNTS, not one. An earlier version reported a single
    /// "occupied" that summed solid and edge cells, which is true and
    /// answers nothing: filling a 4x4 reported 42 because 16 cells
    /// went solid and 26 picked up a shared corner and became rim.
    solid_cells: usize,
    edge_cells: usize,
    void_cells: usize,
    first_corner_row: i32,
    last_corner_row: i32,
    undo_depth: usize,
}

#[derive(Serialize)]
struct CornerOut {
    word: &'static str,
    row: i32,
    k: i32,
    height: i16,
}

#[derive(Serialize)]
struct CellInfo {
    row: i32,
    col: i32,
    /// Word order: +$0, +$2, +$4, +$6.
    heights: [i16; 4],
    corners: Vec<CornerOut>,
    world: (i32, i32),
    occupied: bool,
}

#[derive(Serialize)]
struct RowOut {
    row: i32,
    /// Heights along the corner row, by increasing k from zero.
    heights: Vec<i16>,
}

impl LevelServer {
    pub fn new() -> Self {
        Self {
            level: Arc::new(Mutex::new(Level::new(DEFAULT_ROWS))),
            history: Arc::new(Mutex::new(Vec::new())),
            tool_router: Self::tool_router(),
        }
    }

    fn json<T: Serialize>(value: &T) -> Result<CallToolResult, ErrorData> {
        let text = serde_json::to_string_pretty(value)
            .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
        Ok(CallToolResult::success(vec![ContentBlock::text(text)]))
    }

    /// Remember the level as it stands, before changing it.
    ///
    /// Called by every mutating tool BEFORE it writes, and only once
    /// it has decided the call is going to succeed, so a refused edit
    /// does not spend a history slot on a no-op.
    fn remember(&self, level: &Level) {
        let mut history = self.history.lock().unwrap();
        if history.len() == HISTORY {
            history.remove(0);
        }
        history.push(level.clone());
    }

    fn info(&self, level: &Level) -> LatticeInfo {
        let corners = level.corners();
        let counts = level.counts();
        LatticeInfo {
            rows: level.lattice().rows,
            columns: level.lattice().columns,
            cells: level.cell_count(),
            corners: level.corner_count(),
            solid_cells: counts.solid,
            edge_cells: counts.edge,
            void_cells: counts.void,
            first_corner_row: corners.first().map(|c| c.row).unwrap_or(0),
            last_corner_row: corners.last().map(|c| c.row).unwrap_or(0),
            undo_depth: self.history.lock().unwrap().len(),
        }
    }
}

impl Default for LevelServer {
    fn default() -> Self {
        Self::new()
    }
}

#[tool_router]
impl LevelServer {
    #[tool(
        description = "Start a new level of the given height, entirely VOID. A level is platforms over emptiness, so nothing exists until it is set. Replaces the level under edit. Returns the lattice shape."
    )]
    async fn new_level(
        &self,
        Parameters(a): Parameters<NewLevelArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        if a.rows < 1 {
            return Err(ErrorData::invalid_params(
                format!("rows must be at least 1, got {}", a.rows),
                None,
            ));
        }
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        *level = Level::new(a.rows);
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "The lattice's shape: rows, cells, corners, how many cells have any non-void corner, and the corner row range, which overhangs the cells by one at each end."
    )]
    async fn lattice_info(&self) -> Result<CallToolResult, ErrorData> {
        let level = self.level.lock().unwrap();
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "One cell: its four heights in word order (+$0, +$2, +$4, +$6 = south, west, north, east), the corners they come from, its world position, and whether any corner is non-void."
    )]
    async fn cell_at(
        &self,
        Parameters(a): Parameters<CellArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let level = self.level.lock().unwrap();
        let cell = Cell {
            row: a.row,
            col: a.col,
        };
        let heights = level
            .cell_heights(cell)
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let corners = lattice::cell_corners(cell)
            .iter()
            .enumerate()
            .map(|(i, c)| CornerOut {
                word: WORD_NAMES[i],
                row: c.row,
                k: c.k,
                height: heights[i],
            })
            .collect();
        Self::json(&CellInfo {
            row: a.row,
            col: a.col,
            heights,
            corners,
            world: lattice::cell_world(cell),
            occupied: heights.iter().any(|h| *h != 0),
        })
    }

    #[tool(
        description = "Heights along a span of corner rows, each a list by increasing k from zero. Corner rows run from -1 to the level's row count, because a cell's north corner sits on the row above and its south corner on the row below."
    )]
    async fn get_heights(
        &self,
        Parameters(a): Parameters<GetHeightsArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        if a.rows < 1 {
            return Err(ErrorData::invalid_params(
                format!("rows must be at least 1, got {}", a.rows),
                None,
            ));
        }
        let level = self.level.lock().unwrap();
        let mut out: Vec<RowOut> = Vec::new();
        for row in a.from_row..a.from_row.saturating_add(a.rows) {
            let heights: Vec<i16> = level
                .corners()
                .iter()
                .filter(|c| c.row == row)
                .map(|c| level.height(*c).unwrap_or(0))
                .collect();
            if !heights.is_empty() {
                out.push(RowOut { row, heights });
            }
        }
        Self::json(&out)
    }

    #[tool(
        description = "Set corner heights. Zero is VOID. Corners are SHARED, so one write moves every cell that uses that corner; this is the format's behavior, not a side effect. All or nothing: a corner outside the lattice fails the whole call and writes none of it."
    )]
    async fn set_heights(
        &self,
        Parameters(a): Parameters<SetHeightsArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();

        // CHECK BEFORE WRITING. A partial write leaves the level in a
        // state the caller did not ask for and cannot easily undo,
        // which matters more here than saving a pass.
        for c in &a.corners {
            let corner = Corner { row: c.row, k: c.k };
            level
                .height(corner)
                .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        }
        self.remember(&level);
        for c in &a.corners {
            let corner = Corner { row: c.row, k: c.k };
            level
                .set_height(corner, c.height)
                .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
        }
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "The level as an ASCII map, in world space with the stagger resolved, which is the only way to see its shape: a raw height dump cannot be read down a column because each row's k=0 sits at a different world x. One character per cell: '.' void, ':' edge (the platform rim), '*' solid but sloped, and 0-9A-Z a flat cell at the height the legend names."
    )]
    async fn render(&self) -> Result<CallToolResult, ErrorData> {
        let level = self.level.lock().unwrap();
        Ok(CallToolResult::success(vec![ContentBlock::text(
            render::ascii(&level),
        )]))
    }

    #[tool(
        description = "Set every corner named by the cells in a rectangle, which makes those cells solid. Works in CELL space, so the caller does not do the stagger arithmetic. A rim of edge cells necessarily appears around the rectangle, because boundary corners are shared outward: that is the format's behavior and a platform has a rim. Clipped to the lattice rather than refused, so a rectangle running off a narrowed odd row does the sensible thing. Height zero clears to void."
    )]
    async fn fill_cells(
        &self,
        Parameters(a): Parameters<FillCellsArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let filled = level
            .fill_cells(
                Cell {
                    row: a.from_row,
                    col: a.from_col,
                },
                a.rows,
                a.cols,
                a.height,
            )
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&FillOut {
            filled_cells: filled,
            info,
        })
    }

    #[tool(
        description = "Step back one edit, restoring the level as it stood before the last new_level, set_heights or fill_cells. Up to 32 steps are kept. Refuses when there is nothing to undo rather than silently doing nothing."
    )]
    async fn undo(&self) -> Result<CallToolResult, ErrorData> {
        let previous = self.history.lock().unwrap().pop();
        let Some(previous) = previous else {
            return Err(ErrorData::invalid_params(
                "nothing to undo".to_string(),
                None,
            ));
        };
        let mut level = self.level.lock().unwrap();
        *level = previous;
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "Write the level to a file in the interchange format: line-oriented text, one line per corner row, so a changed corner is a changed line and a level is reviewable in a diff. This is the committed artifact; the editor's own state is not."
    )]
    async fn save(&self, Parameters(a): Parameters<PathArgs>) -> Result<CallToolResult, ErrorData> {
        let level = self.level.lock().unwrap();
        let text = format::write(&level);
        let bytes = text.len();
        std::fs::write(&a.path, &text)
            .map_err(|e| ErrorData::invalid_params(format!("{}: {e}", a.path), None))?;
        let info = self.info(&level);
        Self::json(&SaveOut {
            path: a.path,
            bytes,
            info,
        })
    }

    #[tool(
        description = "Read a level file, replacing the level under edit. Refuses anything it cannot fully account for: a wrong format version, an unknown key, a corner the declared lattice does not have, or a corner the file omits. An omitted corner cannot default to void, because void is a height and not an absence. Undoable."
    )]
    async fn load(&self, Parameters(a): Parameters<PathArgs>) -> Result<CallToolResult, ErrorData> {
        let text = std::fs::read_to_string(&a.path)
            .map_err(|e| ErrorData::invalid_params(format!("{}: {e}", a.path), None))?;
        let loaded = format::parse(&text)
            .map_err(|e| ErrorData::invalid_params(format!("{}: {e}", a.path), None))?;

        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        *level = loaded;
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "Ray cast the level to a PNG and return the image: an orthographic 2:1 dimetric view, one directional light, and ambient so a shadow is dark rather than black. Solid cells become surfaces and a skirt wall drops from every rim, since void is absence and the terrain simply stops there. This is a PREVIEW, not the tile pipeline: the eventual atlas renderer may have no cast shadows, because a cell's pixels must be a pure function of its own corner heights or the tile slice cannot dedup."
    )]
    async fn render_image(
        &self,
        Parameters(a): Parameters<RenderImageArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut opts = raycast::Options::default();
        if let Some(w) = a.width {
            opts.width = w;
        }
        if let Some(h) = a.height {
            opts.height = h;
        }
        if let Some(v) = a.ambient {
            opts.ambient = v;
        }
        if let Some(v) = a.shadows {
            opts.shadows = v;
        }
        if let Some(v) = a.height_unit {
            opts.height_unit = v;
        }
        if let Some(v) = a.skirt {
            opts.skirt = v;
        }
        if let Some(v) = a.light {
            if v.len() != 3 {
                return Err(ErrorData::invalid_params(
                    format!("light needs three components, got {}", v.len()),
                    None,
                ));
            }
            opts.light = raycast::Vec3::new(v[0], v[1], v[2]);
        }
        // A cap, because the cost is per pixel and a careless request
        // would otherwise park the server for minutes.
        if opts.width == 0 || opts.height == 0 || opts.width > 2048 || opts.height > 2048 {
            return Err(ErrorData::invalid_params(
                format!("{}x{} is outside 1..2048", opts.width, opts.height),
                None,
            ));
        }

        let level = self.level.lock().unwrap();
        let image = raycast::render(&level, &opts);
        let png = png::rgb(image.width, image.height, &image.pixels);
        Ok(CallToolResult::success(vec![ContentBlock::image(
            base64::engine::general_purpose::STANDARD.encode(&png),
            "image/png",
        )]))
    }
}

#[tool_handler(router = self.tool_router)]
impl ServerHandler for LevelServer {
    fn get_info(&self) -> ServerConfig {
        ServerConfig::new(ServerCapabilities::builder().enable_tools().build())
            .with_instructions(INSTRUCTIONS)
    }
}

// ---------------------------------------------------------------
// The second round of primitives, found by driving the first five.
// ---------------------------------------------------------------

#[derive(Debug, Deserialize, JsonSchema)]
pub struct FillCellsArgs {
    /// First cell row of the rectangle.
    pub from_row: i32,
    /// First cell column.
    pub from_col: i32,
    /// How many rows of cells.
    pub rows: i32,
    /// How many columns of cells.
    pub cols: i32,
    /// Height for every corner those cells name. Zero clears to void.
    pub height: i16,
}

#[derive(Serialize)]
struct FillOut {
    filled_cells: usize,
    #[serde(flatten)]
    info: LatticeInfo,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct PathArgs {
    /// Absolute path. A relative one resolves against the server's
    /// working directory, which the client chooses, so it is rarely
    /// what the caller meant.
    pub path: String,
}

#[derive(Serialize)]
struct SaveOut {
    path: String,
    bytes: usize,
    #[serde(flatten)]
    info: LatticeInfo,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RenderImageArgs {
    /// Image width in pixels. Default 640.
    pub width: Option<u32>,
    /// Image height in pixels. Default 480.
    pub height: Option<u32>,
    /// Light with the sun behind a surface, 0 to 1. Default 0.35, and
    /// not zero: with one light, everything facing away would be the
    /// background color and the level would read as holes.
    pub ambient: Option<f64>,
    /// Cast shadows. Default true.
    pub shadows: Option<bool>,
    /// Where the light comes FROM, as x, y, z in world space.
    pub light: Option<Vec<f64>>,
    /// World height one unit of the format's height makes. Default 64,
    /// the classifier's own band width, and a guess: the real ratio is
    /// unmeasured.
    pub height_unit: Option<f64>,
    /// How far a platform's side wall drops, in cells. Default 3.
    pub skirt: Option<f64>,
}
