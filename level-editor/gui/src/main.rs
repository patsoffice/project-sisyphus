//! The level editor's window.
//!
//! WHAT THIS OWNS IS A LEVEL AND NOTHING ELSE. There is no second
//! model of the course here, no scene graph and no display list: a
//! frame is drawn from whatever the `Level` says now, and an edit is a
//! call on it. That is what keeps this window, the CLI and the MCP
//! server showing the same course, and it is why an immediate mode
//! toolkit fits.
//!
//! A CLICK IS ANSWERED BY THE CASTER, NOT BY ARITHMETIC. The render
//! hands back what the ray through each pixel struck, so turning a
//! click into a facet is a lookup. Inverting the projection instead
//! would be right about flat ground and wrong about everything that
//! stands on it, because a facet, the skirt below it and a rail over
//! it are at the same place on screen.

mod render;

use std::path::PathBuf;

use eframe::egui;
use level_editor_core::format;
use level_editor_core::lattice::Corner;
use level_editor_core::level::Level;
use level_editor_core::pipe::{Anchor, Pipe};
use level_editor_core::raycast::{self, Image, Options, Pick};

use render::Renderer;

/// The canvas the course is drawn on, with the course scaled to fit.
///
/// FIXED, AND NOT THE PANEL'S SIZE. Following the window would re-render
/// the whole course on every pixel of a resize, and picking would have
/// to cope with a buffer that changes shape under it. Zoom moves the
/// picture; this decides how much of one there is.
const CANVAS: [u32; 2] = [560, 900];

/// Height words per pixel of drag, before the fine modifier.
///
/// ONE WORD IS ABOUT A PIXEL at the arcade's own scale, so dragging by
/// one word a pixel would be exactly as coarse as the picture and no
/// use for shaping. This is deliberately coarser, with shift for the
/// fine pass.
const DRAG_WORDS: f32 = 4.0;

/// The options the window edits under: a draft, and picking on.
fn draft() -> Options {
    Options {
        width: CANVAS[0],
        height: CANVAS[1],
        // A DRAFT WHILE EDITING. Sixteen rays a pixel is what the
        // arcade's art is and what a judgment against it needs; it is
        // ten times the wait and says nothing a placement decision
        // wants.
        samples: 1,
        pick: true,
        ..Options::default()
    }
}

fn main() -> eframe::Result {
    let mut args = std::env::args().skip(1);
    let first = args.next();
    if first.as_deref() == Some("--check") {
        check(args.next().map(PathBuf::from));
    }
    let path = first.map(PathBuf::from);
    eframe::run_native(
        "Marble Madness level editor",
        eframe::NativeOptions {
            viewport: egui::ViewportBuilder::default().with_inner_size([1180.0, 940.0]),
            ..Default::default()
        },
        Box::new(|cc| Ok(Box::new(App::new(cc, path)))),
    )
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Mode {
    Rails,
    Terrain,
}

/// A terrain drag in progress.
///
/// THE HEIGHT IT STARTED AT, NOT THE LAST ONE WRITTEN. Accumulating a
/// delta a frame drifts, because the frames are not evenly spaced and
/// a dropped one is lost height; measuring the whole gesture from
/// where it began means letting go at the same place puts the ground
/// back exactly.
struct Drag {
    facet: Corner,
    from: i16,
    origin: egui::Pos2,
}

/// A finished picture, with what each of its pixels is.
struct Shot {
    texture: egui::TextureHandle,
    picks: Vec<Option<Pick>>,
    width: usize,
    height: usize,
}

struct App {
    level: Level,
    path: Option<PathBuf>,
    status: String,
    mode: Mode,
    renderer: Renderer,
    shot: Option<Shot>,
    opts: Options,
    zoom: f32,
    /// The run being laid, not yet part of the level.
    run: Vec<Anchor>,
    drag: Option<Drag>,
    under: Option<Pick>,
    dirty: bool,
}

impl App {
    fn new(cc: &eframe::CreationContext<'_>, path: Option<PathBuf>) -> Self {
        let (level, status) = match &path {
            Some(p) => match level_editor_art::load_level(p) {
                Ok(level) => (level, format!("opened {}", p.display())),
                Err(e) => (Level::new(24), e),
            },
            None => (
                Level::new(24),
                "no level given: pass one on the command line".to_string(),
            ),
        };
        let mut app = Self {
            level,
            path,
            status,
            mode: Mode::Rails,
            renderer: Renderer::new(cc.egui_ctx.clone()),
            shot: None,
            opts: draft(),
            zoom: 1.0,
            run: Vec::new(),
            drag: None,
            under: None,
            dirty: false,
        };
        app.redraw();
        app
    }

    fn redraw(&mut self) {
        self.renderer.request(&self.level, &self.opts);
    }

    fn take(&mut self, ctx: &egui::Context, image: Image) {
        let size = [image.width as usize, image.height as usize];
        let color = egui::ColorImage::from_rgb(size, &image.pixels);
        self.shot = Some(Shot {
            texture: ctx.load_texture("course", color, egui::TextureOptions::NEAREST),
            picks: image.picks,
            width: size[0],
            height: size[1],
        });
    }

    /// What the picture holds at `pos`, if the picture reaches there.
    fn pick_at(&self, rect: egui::Rect, pos: egui::Pos2) -> Option<Pick> {
        let shot = self.shot.as_ref()?;
        let rel = pos - rect.min;
        let (x, y) = (rel.x / self.zoom, rel.y / self.zoom);
        if x < 0.0 || y < 0.0 {
            return None;
        }
        let (x, y) = (x as usize, y as usize);
        if x >= shot.width || y >= shot.height {
            return None;
        }
        shot.picks.get(y * shot.width + x).copied().flatten()
    }

    fn commit_run(&mut self) {
        let pipe = match Pipe::new(self.run.clone()) {
            Ok(pipe) => pipe,
            Err(e) => {
                self.status = e;
                return;
            }
        };
        match self.level.add_pipe(pipe) {
            Ok(()) => {
                self.status = format!("laid a run of {} anchors", self.run.len());
                self.run.clear();
                self.dirty = true;
                self.redraw();
            }
            Err(e) => self.status = e,
        }
    }

    fn save(&mut self) {
        let Some(path) = self.path.clone() else {
            self.status = "no path to save to: this level was not opened from a file".into();
            return;
        };
        match std::fs::write(&path, format::write(&self.level)) {
            Ok(()) => {
                self.dirty = false;
                self.status = format!("wrote {}, as the writer spells it", path.display());
            }
            Err(e) => self.status = format!("{}: {e}", path.display()),
        }
    }
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        if let Some(image) = self.renderer.poll() {
            self.take(ctx, image);
        }
        self.top_bar(ctx);
        self.tools(ctx);
        self.foot(ctx);
        self.canvas(ctx);
    }
}

impl App {
    fn top_bar(&mut self, ctx: &egui::Context) {
        egui::TopBottomPanel::top("bar").show(ctx, |ui| {
            ui.horizontal(|ui| {
                let save = ui
                    .button(if self.dirty { "Save *" } else { "Save" })
                    .on_hover_text(
                        "Writes the level from the model, the way the writer \
                         spells it. Anything hand written in the file that the \
                         writer does not produce is not kept.",
                    );
                if save.clicked() {
                    self.save();
                }
                ui.separator();
                ui.selectable_value(&mut self.mode, Mode::Rails, "Rails");
                ui.selectable_value(&mut self.mode, Mode::Terrain, "Terrain");
                ui.separator();
                ui.label("zoom");
                ui.add(egui::Slider::new(&mut self.zoom, 0.5..=4.0).step_by(0.5));
                ui.separator();
                let mut arcade = self.opts.cell_pixels.is_some();
                if ui
                    .checkbox(&mut arcade, "arcade scale")
                    .on_hover_text(
                        "Draw one cell 16 pixels across, which is the arcade's \
                         own, instead of scaling the course to fit the canvas. \
                         A course longer than the canvas then runs off it.",
                    )
                    .changed()
                {
                    self.opts.cell_pixels = arcade.then_some(16.0);
                    self.redraw();
                }
                if ui
                    .button("Final render")
                    .on_hover_text("Sixteen rays a pixel, which is what Atari used. Once.")
                    .clicked()
                {
                    let mut fine = self.opts;
                    fine.samples = raycast::SAMPLE_GRID;
                    self.renderer.request(&self.level, &fine);
                }
                if self.renderer.busy() {
                    ui.spinner();
                }
            });
        });
    }

    fn tools(&mut self, ctx: &egui::Context) {
        egui::SidePanel::left("tools")
            .default_width(260.0)
            .show(ctx, |ui| match self.mode {
                Mode::Rails => self.rail_tools(ui),
                Mode::Terrain => self.terrain_tools(ui),
            });
    }

    fn rail_tools(&mut self, ui: &mut egui::Ui) {
        ui.heading("Rails");
        ui.label(
            "Click the ground to put an anchor in the middle of that facet. \
             Shift-click puts a foot, which sits on the ground instead of \
             riding over it: the leg into a foot from the facet above it is \
             the post a fence stands on.",
        );
        ui.separator();
        ui.label(format!("laying {} anchor(s)", self.run.len()));
        for a in &self.run {
            ui.monospace(format!(
                "{},{}{}",
                a.facet.row,
                a.facet.k,
                if a.foot { "f" } else { "" }
            ));
        }
        ui.horizontal(|ui| {
            if ui
                .add_enabled(self.run.len() >= 2, egui::Button::new("Commit"))
                .clicked()
            {
                self.commit_run();
            }
            if ui
                .add_enabled(!self.run.is_empty(), egui::Button::new("Discard"))
                .clicked()
            {
                self.run.clear();
            }
        });
        ui.separator();
        ui.label(format!("{} run(s) on the course", self.level.pipes().len()));
        if ui.button("Clear all rails").clicked() {
            let n = self.level.clear_pipes();
            self.status = format!("removed {n} run(s)");
            self.dirty = true;
            self.redraw();
        }
    }

    fn terrain_tools(&mut self, ui: &mut egui::Ui) {
        ui.heading("Terrain");
        ui.label(
            "Drag a facet up or down. Hold shift for a finer pass.\n\n\
             A facet's height is kept four times over, once in each cell \
             that carries its corner, so raising one writes all four and the \
             copies stay in step.",
        );
        ui.separator();
        match self.under {
            Some(Pick::Top(f)) | Some(Pick::Wall(f)) => {
                ui.monospace(format!("facet {},{}", f.row, f.k));
                match self.level.height(f) {
                    Ok(h) => ui.monospace(format!("height {h}")),
                    Err(e) => ui.monospace(format!("{e}")),
                };
            }
            Some(Pick::Rail(i)) => {
                ui.monospace(format!("rail, run {i}"));
            }
            None => {
                ui.monospace("nothing under the pointer");
            }
        }
    }

    fn foot(&mut self, ctx: &egui::Context) {
        egui::TopBottomPanel::bottom("status").show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.label(&self.status);
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    let what = match self.under {
                        Some(Pick::Top(f)) => format!("surface {},{}", f.row, f.k),
                        Some(Pick::Wall(f)) => format!("skirt of {},{}", f.row, f.k),
                        Some(Pick::Rail(i)) => format!("rail {i}"),
                        None => "void".to_string(),
                    };
                    ui.monospace(what);
                });
            });
        });
    }

    fn canvas(&mut self, ctx: &egui::Context) {
        egui::CentralPanel::default().show(ctx, |ui| {
            let Some((id, w, h)) = self
                .shot
                .as_ref()
                .map(|s| (s.texture.id(), s.width, s.height))
            else {
                ui.label("drawing the course");
                return;
            };
            let size = egui::vec2(w as f32 * self.zoom, h as f32 * self.zoom);
            egui::ScrollArea::both().show(ui, |ui| {
                let (rect, response) = ui.allocate_exact_size(size, egui::Sense::click_and_drag());
                ui.painter().image(
                    id,
                    rect,
                    egui::Rect::from_min_max(egui::pos2(0.0, 0.0), egui::pos2(1.0, 1.0)),
                    egui::Color32::WHITE,
                );
                self.interact(ui, rect, &response);
            });
        });
    }

    fn interact(&mut self, ui: &egui::Ui, rect: egui::Rect, response: &egui::Response) {
        self.under = response.hover_pos().and_then(|p| self.pick_at(rect, p));
        let shift = ui.input(|i| i.modifiers.shift);
        match self.mode {
            Mode::Rails => {
                if response.clicked() {
                    match self.under {
                        Some(Pick::Top(facet)) => {
                            self.run.push(if shift {
                                Anchor::foot(facet.row, facet.k)
                            } else {
                                Anchor::at(facet.row, facet.k)
                            });
                            self.status = format!("anchor at facet {},{}", facet.row, facet.k);
                        }
                        _ => {
                            self.status =
                                "a rail fastens to the ground, so click the surface".into();
                        }
                    }
                }
            }
            Mode::Terrain => {
                if response.drag_started() {
                    self.drag = match (self.under, response.interact_pointer_pos()) {
                        (Some(Pick::Top(facet)), Some(origin)) => {
                            self.level.height(facet).ok().map(|from| Drag {
                                facet,
                                from,
                                origin,
                            })
                        }
                        _ => None,
                    };
                }
                if response.dragged()
                    && let (Some(drag), Some(pos)) =
                        (self.drag.as_ref(), response.interact_pointer_pos())
                {
                    let step = if shift { DRAG_WORDS / 8.0 } else { DRAG_WORDS };
                    let up = (drag.origin.y - pos.y) / self.zoom * step;
                    let want = (f32::from(drag.from) + up).round();
                    let want = want.clamp(f32::from(i16::MIN), f32::from(i16::MAX)) as i16;
                    let (facet, now) = (drag.facet, self.level.height(drag.facet).ok());
                    // ONLY WHEN IT MOVED. A drag reports on every
                    // frame, moving or not, and asking for a render
                    // that would come out identical is a third of a
                    // second of the worker spent on nothing.
                    if now != Some(want) {
                        match self.level.set_height(facet, want) {
                            Ok(()) => {
                                self.status = format!("facet {},{} at {want}", facet.row, facet.k);
                                self.dirty = true;
                                self.redraw();
                            }
                            Err(e) => self.status = format!("{e}"),
                        }
                    }
                }
                if response.drag_stopped() {
                    self.drag = None;
                }
            }
        }
    }
}

/// Load a level, draw it once and say what came back, with no window.
///
/// EVERY PART OF THE WINDOW BUT THE WINDOW. What can be wrong here
/// without a toolkit saying so is the path this all rests on: that the
/// level loads with its art beside it, that the caster has something
/// to draw at this canvas, and that the picks name what was drawn. A
/// window that opens on an empty canvas looks exactly like one that
/// opens on a course scaled off the edge of it, and neither is a crash.
fn check(path: Option<PathBuf>) -> ! {
    let Some(path) = path else {
        eprintln!("--check wants a level file");
        std::process::exit(2);
    };
    let level = match level_editor_art::load_level(&path) {
        Ok(level) => level,
        Err(e) => {
            eprintln!("{e}");
            std::process::exit(1);
        }
    };
    let image = raycast::render(&level, &draft());

    let (mut top, mut skirt, mut rail, mut void) = (0u32, 0u32, 0u32, 0u32);
    for p in &image.picks {
        match p {
            Some(Pick::Top(_)) => top += 1,
            Some(Pick::Wall(_)) => skirt += 1,
            Some(Pick::Rail(_)) => rail += 1,
            None => void += 1,
        }
    }
    println!(
        "{}: {} corners, {} run(s), {} decal(s)",
        path.display(),
        level.corner_count(),
        level.pipes().len(),
        level.decals().len()
    );
    println!(
        "{}x{} canvas: {top} surface, {skirt} skirt, {rail} rail, {void} void",
        image.width, image.height
    );
    if top == 0 {
        eprintln!("the canvas came back with no surface on it");
        std::process::exit(1);
    }
    std::process::exit(0);
}
