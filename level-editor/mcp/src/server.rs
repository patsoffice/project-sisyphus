//! The MCP surface: tool schemas, descriptions, and the hop to core.
//!
//! Every tool is a synchronous call into `level_editor_core`, so this
//! crate holds the protocol and nothing else. The level under edit is
//! shared state behind a mutex, because the handler is cloned per
//! request while the level is one thing.

use std::sync::{Arc, Mutex};

use level_editor_core::lattice::{self, Cell, Corner};
use level_editor_core::level::Level;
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

/// The MCP server. One level under edit.
#[derive(Clone)]
pub struct LevelServer {
    level: Arc<Mutex<Level>>,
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
    occupied_cells: usize,
    first_corner_row: i32,
    last_corner_row: i32,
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
            tool_router: Self::tool_router(),
        }
    }

    fn json<T: Serialize>(value: &T) -> Result<CallToolResult, ErrorData> {
        let text = serde_json::to_string_pretty(value)
            .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
        Ok(CallToolResult::success(vec![ContentBlock::text(text)]))
    }

    fn info(level: &Level) -> LatticeInfo {
        let corners = level.corners();
        LatticeInfo {
            rows: level.lattice().rows,
            columns: level.lattice().columns,
            cells: level.cell_count(),
            corners: level.corner_count(),
            occupied_cells: level.occupied_cells(),
            first_corner_row: corners.first().map(|c| c.row).unwrap_or(0),
            last_corner_row: corners.last().map(|c| c.row).unwrap_or(0),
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
        *level = Level::new(a.rows);
        Self::json(&Self::info(&level))
    }

    #[tool(
        description = "The lattice's shape: rows, cells, corners, how many cells have any non-void corner, and the corner row range, which overhangs the cells by one at each end."
    )]
    async fn lattice_info(&self) -> Result<CallToolResult, ErrorData> {
        let level = self.level.lock().unwrap();
        Self::json(&Self::info(&level))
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
        for c in &a.corners {
            let corner = Corner { row: c.row, k: c.k };
            level
                .set_height(corner, c.height)
                .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
        }
        Self::json(&Self::info(&level))
    }
}

#[tool_handler(router = self.tool_router)]
impl ServerHandler for LevelServer {
    fn get_info(&self) -> ServerConfig {
        ServerConfig::new(ServerCapabilities::builder().enable_tools().build())
            .with_instructions(INSTRUCTIONS)
    }
}
