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
use level_editor_core::pipe::{Anchor, Pipe};
use level_editor_core::{png, raycast, render, shapes};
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
which is north, east, south, west on screen. Rails are separate from the field: draw_rail \
walks a fence from a facet along headings, and a rail reads its own height off the terrain \
under it, so there is none to give. Its posts option stands the run's ends on the ground, \
which is what makes a rail read as fastened down rather than floating. An anchor names a \
FACET, the diamond a render draws, which is half a cell off the cell of the same name.";

/// Level 1's own height, the header's +$18, as a default worth having.
const DEFAULT_ROWS: i32 = 0xA0;

/// Indexed by word, so the compass name follows `lattice`'s constants
/// rather than being spelled twice.
const WORD_NAMES: [&str; 4] = ["+$0 north", "+$2 east", "+$4 south", "+$6 west"];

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
pub struct CellWords {
    pub row: i32,
    pub col: i32,
    /// The cell's four words, `+$0 +$2 +$4 +$6`, north east south
    /// west. Zero is void.
    pub heights: [i16; 4],
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct SetCellsArgs {
    /// Cells to write, each with its own four words.
    pub cells: Vec<CellWords>,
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

    /// What every rail tool answers with: where the rails are, and how
    /// high each anchor came out once the terrain was read.
    ///
    /// THE HEIGHTS ARE THE ANSWER, not an echo of the request. Nothing
    /// in the file says how high a rail is, so a caller that lays one
    /// over the wrong platform has no other way to find out: a height
    /// well under its neighbors' is a rail down a hole. A foot's
    /// height is the ground's, and the gap to the anchor above it is
    /// the post.
    fn rail_value(level: &Level) -> RailOut {
        RailOut {
            rails: level
                .pipes()
                .iter()
                .map(|p| RailInfo {
                    anchors: p
                        .anchors()
                        .iter()
                        .map(|a| AnchorOut {
                            row: a.facet.row,
                            k: a.facet.k,
                            foot: a.foot,
                            height: level.anchor_height(*a),
                        })
                        .collect(),
                })
                .collect(),
            removed: None,
        }
    }

    fn rail_report(level: &Level) -> Result<CallToolResult, ErrorData> {
        Self::json(&Self::rail_value(level))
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
        description = "One cell: its four heights in word order (+$0, +$2, +$4, +$6 = north, east, south, west), the corners they come from, its world position, and whether any corner is non-void."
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
        description = "Set a cell's four words outright: +$0, +$2, +$4, +$6, which are its north, east, south and west corners. Zero is VOID. This is the setter that matches the ROM, where every cell holds its own four heights: give two neighboring cells different heights for the edge between them and that edge is a WALL. set_heights cannot express that, since it keeps the copies in step. All or nothing: a cell outside the lattice fails the whole call and writes none of it."
    )]
    async fn set_cells(
        &self,
        Parameters(a): Parameters<SetCellsArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();

        // CHECK BEFORE WRITING, as set_heights does: a partial write
        // leaves the level in a state the caller did not ask for.
        for c in &a.cells {
            let cell = Cell {
                row: c.row,
                col: c.col,
            };
            level
                .cell_heights(cell)
                .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        }
        self.remember(&level);
        for c in &a.cells {
            let cell = Cell {
                row: c.row,
                col: c.col,
            };
            level
                .set_cell_heights(cell, c.heights)
                .map_err(|e| ErrorData::internal_error(e.to_string(), None))?;
        }
        Self::json(&self.info(&level))
    }

    #[tool(
        description = "Set corner heights, moving every cell that touches each corner so they stay in step. Zero is VOID. A CONVENIENCE OVER THE STORAGE, not a property of it: a cell owns its own four words, so this is the right tool for sculpting a continuous surface and the wrong one for a step. Use set_cells for a wall. All or nothing: a corner outside the lattice fails the whole call and writes none of it."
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
        description = "Set every cell in a rectangle to one height, which makes exactly those cells solid. Works in CELL space, so the caller does not do the stagger arithmetic. No rim: a cell owns its four words, so filling does not reach the neighbors and the block comes out hard edged. Clipped to the lattice rather than refused, so a rectangle running off a narrowed odd row does the sensible thing. Height zero clears to void."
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
        // THROUGH THE ART LOADER, so a level that paints loads here
        // with its paint. The plain reader refuses one rather than
        // dropping the decals, and a level editor that could not open
        // the level it just saved would be the result.
        let loaded = level_editor_art::load_level(std::path::Path::new(&a.path))
            .map_err(|e| ErrorData::invalid_params(e, None))?;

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

    #[tool(
        description = "Grade a rectangle from one height to another: a ramp, which is how a marble gets between platforms. Pass `treads` for flat terraces instead of a smooth slope, as the Aerial Race's descents are. Grades the CORNERS, so the surface really slopes; setting each cell to its own height would leave a staircase, since neighbors overwrite the corners they share. `axis` is \"row\" to run down the screen or \"col\" to run across it."
    )]
    async fn ramp(&self, Parameters(a): Parameters<RampArgs>) -> Result<CallToolResult, ErrorData> {
        let axis = parse_axis(&a.axis)?;
        let region = a.region.to_region();
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let wrote = match a.treads {
            Some(treads) => level.steps(region, a.start, a.end, treads, axis),
            None => level.ramp(region, a.start, a.end, axis),
        }
        .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&ShapeOut {
            corners_written: wrote,
            info,
        })
    }

    #[tool(
        description = "Raise the edge of a rectangle by `delta`, leaving its inside alone: the lip a platform carries so a marble does not roll off. A void corner stays void, since a rim is a lip on terrain that exists and raising nothing would conjure a cell out of the surrounding emptiness. Relative, so it works on a ramp as readily as on a flat."
    )]
    async fn rim(&self, Parameters(a): Parameters<RimArgs>) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let wrote = level
            .rim(a.region.to_region(), a.delta)
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&ShapeOut {
            corners_written: wrote,
            info,
        })
    }

    #[tool(
        description = "Fit a run between two platforms, taking their OWN heights so it meets what is already there. Walks out to each platform's edge first, so an endpoint can be any cell on it rather than the exact edge, and ramps only the gap, leaving both platforms flat. REFUSES rather than drawing a cliff: if the drop is too sharp for the distance it reports what the run would need and what it was allowed, so you can move an endpoint, level a platform, or raise max_grade knowing by how much. The endpoints must share a row or a column, since a run follows one of the lattice's two world diagonals; turn a corner with two connections."
    )]
    async fn connect(
        &self,
        Parameters(a): Parameters<ConnectArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let from = Cell {
            row: a.from_row,
            col: a.from_col,
        };
        let to = Cell {
            row: a.to_row,
            col: a.to_col,
        };
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let made = level
            .connect(
                from,
                to,
                a.width.unwrap_or(1),
                a.max_grade.unwrap_or(shapes::MAX_GRADE),
            )
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&ConnectOut {
            length: made.length,
            width: made.width,
            from_height: made.from_height,
            to_height: made.to_height,
            grade: made.grade,
            info,
        })
    }

    #[tool(
        description = "Fill only the border of a rectangle, leaving its middle alone: the frame a maze is made of, and what Marble Madness II's concentric rings are, a few of these at decreasing size. Height zero clears the band to void, which is how a moat or a gap in a floor gets cut."
    )]
    async fn ring(&self, Parameters(a): Parameters<RingArgs>) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let wrote = level
            .ring(a.region.to_region(), a.thickness, a.height)
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&ShapeOut {
            corners_written: wrote,
            info,
        })
    }

    #[tool(
        description = "Fence a course with a rail: a run of pipe through the facets you name, bending at each one. An anchor stands in the MIDDLE OF A FACET, the diamond a render draws, which is half a cell off the height cell of the same name: a cell center is the seam where four facets meet, and a rail does not stand on a seam. A rail rides a little over the terrain under it and takes the slope of a ramp it crosses, so an anchor is a PLACE and carries no height: move the ground and the rail moves with it. Legs are straight, so name the bends and not every facet between them. Two runs that share an anchor merge there with no seam, and a free end is rounded, so a fence of several runs needs no special casing. Set foot on an anchor to put it on the ground instead of over it: name a facet twice, once with foot and once without, and the leg between them is the vertical post a fence stands on. Refused over void, where there is no terrain to fasten to."
    )]
    async fn add_rail(
        &self,
        Parameters(a): Parameters<RailArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let anchors: Vec<Anchor> = a
            .anchors
            .iter()
            .map(|p| {
                if p.foot.unwrap_or(false) {
                    Anchor::foot(p.row, p.k)
                } else {
                    Anchor::at(p.row, p.k)
                }
            })
            .collect();
        let pipe = Pipe::new(anchors).map_err(|e| ErrorData::invalid_params(e, None))?;
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        level
            .add_pipe(pipe)
            .map_err(|e| ErrorData::invalid_params(e, None))?;
        Self::rail_report(&level)
    }

    #[tool(
        description = "Lay a rail by walking: start at a facet and give the legs as a heading and a distance in cells, the way a rail is read off a map. A heading is one of northeast, northwest, southeast and southwest, which are the four directions a run can go on the screen and the four world axes, so a run along one draws straight. Doing this by hand means a staircase, because a diagonal run advances its column every OTHER row. Set posts to stand this run's two ends on the ground. Same rail as add_rail once it is laid: this only works out the anchors."
    )]
    async fn draw_rail(
        &self,
        Parameters(a): Parameters<DrawRailArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut at = Corner { row: a.row, k: a.k };
        let mut anchors = vec![Anchor::at(at.row, at.k)];
        for leg in &a.legs {
            let heading = lattice::Heading::parse(&leg.heading).ok_or_else(|| {
                ErrorData::invalid_params(
                    format!(
                        "`{}` is not a heading; use one of {}",
                        leg.heading,
                        lattice::Heading::NAMES.join(", ")
                    ),
                    None,
                )
            })?;
            at = lattice::facet_along(at, heading, leg.cells);
            anchors.push(Anchor::at(at.row, at.k));
        }
        // THIS RUN'S OWN ENDS, which is why it is asked for rather than
        // worked out. A bent fence written as two runs has a shared
        // anchor that is a free end of both, and posting free ends
        // automatically would stand a post in the middle of it.
        if a.posts.unwrap_or(false) {
            let head = anchors[0].facet;
            let tail = anchors[anchors.len() - 1].facet;
            anchors.insert(0, Anchor::foot(head.row, head.k));
            anchors.push(Anchor::foot(tail.row, tail.k));
        }
        let pipe = Pipe::new(anchors).map_err(|e| ErrorData::invalid_params(e, None))?;
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        level
            .add_pipe(pipe)
            .map_err(|e| ErrorData::invalid_params(e, None))?;
        Self::rail_report(&level)
    }

    #[tool(
        description = "Take every rail off the level, leaving the terrain alone. Undoable, like any other edit: this is for trying a fence, looking at it, and laying it again somewhere else."
    )]
    async fn clear_rails(&self) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let gone = level.clear_pipes();
        let mut out = Self::rail_value(&level);
        out.removed = Some(gone);
        Self::json(&out)
    }

    #[tool(
        description = "Reflect a region's left half onto its right, about its own center. Nearly every Marble Madness II maze is bilaterally symmetric, so the way to author one is to build half and mirror it. ONE WAY on purpose: a full reflection is not reversible here, because the mirror line snaps to the lattice and moves by up to half a cell, so reflecting everything maps the corners onto a shifted set and a second pass gives a third answer. Copying left onto right leaves the source alone, so running it twice is the same as running it once."
    )]
    async fn mirror(
        &self,
        Parameters(a): Parameters<RegionArgs>,
    ) -> Result<CallToolResult, ErrorData> {
        let mut level = self.level.lock().unwrap();
        self.remember(&level);
        let wrote = level
            .mirror(a.to_region())
            .map_err(|e| ErrorData::invalid_params(e.to_string(), None))?;
        let info = self.info(&level);
        Self::json(&ShapeOut {
            corners_written: wrote,
            info,
        })
    }
}

/// "row" or "col", refused by name rather than silently defaulted: a
/// run laid along the wrong axis looks like a bug in the lattice.
fn parse_axis(word: &str) -> Result<shapes::Axis, ErrorData> {
    match word.to_ascii_lowercase().as_str() {
        "row" | "rows" => Ok(shapes::Axis::Row),
        "col" | "cols" | "column" | "columns" => Ok(shapes::Axis::Col),
        other => Err(ErrorData::invalid_params(
            format!("axis must be \"row\" or \"col\", got \"{other}\""),
            None,
        )),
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

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RegionArgs {
    pub from_row: i32,
    pub from_col: i32,
    pub rows: i32,
    pub cols: i32,
}

impl RegionArgs {
    fn to_region(&self) -> shapes::Region {
        shapes::Region::new(self.from_row, self.from_col, self.rows, self.cols)
    }
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RampArgs {
    #[serde(flatten)]
    pub region: RegionArgs,
    /// Height at the near end of the run.
    pub start: i16,
    /// Height at the far end.
    pub end: i16,
    /// "row" grades down the screen, "col" across it.
    pub axis: String,
    /// Flat treads instead of a smooth slope, as the Aerial Race's
    /// descents are. Omit for a ramp.
    pub treads: Option<i32>,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RimArgs {
    #[serde(flatten)]
    pub region: RegionArgs,
    /// How much to lift the edge by, relative to what is there.
    pub delta: i16,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct ConnectArgs {
    pub from_row: i32,
    pub from_col: i32,
    pub to_row: i32,
    pub to_col: i32,
    /// Cells across the run. Default 1.
    pub width: Option<i32>,
    /// Steepest height per cell allowed. Default 64, the classifier's
    /// own band width, which is a plausible ceiling and not a
    /// measured one.
    pub max_grade: Option<f64>,
}

#[derive(Serialize)]
struct ShapeOut {
    corners_written: usize,
    #[serde(flatten)]
    info: LatticeInfo,
}

#[derive(Serialize)]
struct ConnectOut {
    length: i32,
    width: i32,
    from_height: i16,
    to_height: i16,
    grade: f64,
    #[serde(flatten)]
    info: LatticeInfo,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RingArgs {
    #[serde(flatten)]
    pub region: RegionArgs,
    /// How many cells deep the band is. A thickness that swallows the
    /// rectangle is just a fill.
    pub thickness: i32,
    /// Height for the band. Zero clears it to void, which is how a
    /// moat or a gap in a floor gets cut.
    pub height: i16,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct AnchorArg {
    /// The facet the anchor stands in the middle of, named by the
    /// lattice corner that indexes it. A facet is the diamond a render
    /// draws, which sits half a cell off the height cell of the same
    /// name, so these are NOT cell coordinates.
    pub row: i32,
    pub k: i32,
    /// Stand this anchor on the ground rather than over it. Naming one
    /// facet twice, with foot and without, draws the vertical post a
    /// fence stands on.
    pub foot: Option<bool>,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct RailArgs {
    /// The cells the run passes through, in order. Two at least, and
    /// the legs between them are straight.
    pub anchors: Vec<AnchorArg>,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct LegArg {
    /// northeast, northwest, southeast or southwest. These are the
    /// four directions a run goes on the screen.
    pub heading: String,
    /// How far to go, in cells.
    pub cells: i32,
}

#[derive(Debug, Deserialize, JsonSchema)]
pub struct DrawRailArgs {
    /// The facet the run starts in the middle of, named by the lattice
    /// corner that indexes it. Not a cell: the two sit half a cell
    /// apart.
    pub row: i32,
    pub k: i32,
    /// The legs, walked in order from the start.
    pub legs: Vec<LegArg>,
    /// Stand the run's two ends on the ground with a short vertical
    /// post each, the way the arcade's fences are footed. Off by
    /// default, because an end shared with another run is not a free
    /// end.
    pub posts: Option<bool>,
}

#[derive(Serialize)]
struct AnchorOut {
    /// The facet this anchor stands in the middle of.
    row: i32,
    k: i32,
    /// On the ground rather than over it, which is the bottom of a
    /// post.
    foot: bool,
    /// How high the rail came out here, read off the terrain. Null
    /// where the cell is void, which `add_pipe` refuses.
    height: Option<i16>,
}

#[derive(Serialize)]
struct RailInfo {
    anchors: Vec<AnchorOut>,
}

#[derive(Serialize)]
struct RailOut {
    rails: Vec<RailInfo>,
    #[serde(skip_serializing_if = "Option::is_none")]
    removed: Option<usize>,
}
