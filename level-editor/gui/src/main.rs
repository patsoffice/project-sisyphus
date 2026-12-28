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

use std::path::{Path, PathBuf};

use eframe::egui;
use level_editor_core::decal::Decal;
use level_editor_core::format;
use level_editor_core::lattice::{self, Cell, Corner};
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
    Decals,
}

/// The art a level could lay, as a decal's source would spell it.
///
/// LOOKED FOR BESIDE THE LEVEL, not anywhere on the disk, because a
/// decal's source is read relative to the level file: art the editor
/// offered from elsewhere would write a source that cannot be loaded
/// back. The level's own `art/` is the one place both agree on.
///
/// Sorted, so the list does not reshuffle between runs and move the
/// entry under the pointer. Directory order is whatever the filesystem
/// hands back, which is stable on nothing.
fn art_beside(level: &Path) -> Vec<String> {
    let Some(dir) = level.parent() else {
        return Vec::new();
    };
    let Ok(entries) = std::fs::read_dir(dir.join("art")) else {
        return Vec::new();
    };
    let mut found: Vec<String> = entries
        .filter_map(|e| {
            let name = e.ok()?.file_name().into_string().ok()?;
            name.to_ascii_lowercase()
                .ends_with(".png")
                .then(|| format!("art/{name}"))
        })
        .collect();
    found.sort();
    found
}

/// A decal being dragged across the ground.
///
/// THE CELL THE DRAG STARTED ON AND WHERE THE DECAL WAS, for the reason
/// `Drag` keeps a starting height: the move is measured from where the
/// gesture began, so letting go back at the start leaves the decal
/// exactly where it was. Stepping the origin by each frame's delta
/// instead would drift by a cell every time two frames landed in one.
struct Haul {
    from: Cell,
    was: Cell,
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
    spots: Vec<Option<(f32, f32)>>,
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
    run: Vec<Lay>,
    /// Whether a freshly clicked anchor asks for a post. A default for
    /// the next click and nothing more: each anchor carries its own.
    posts: bool,
    /// The run a click selected, by its index among the level's.
    selected: Option<usize>,
    /// What `Edit` pulled off the course, so `Discard` can put it back.
    taken: Option<Pipe>,
    drag: Option<Drag>,
    under: Option<Pick>,
    /// The cell the pointer is over, which is what a decal is placed
    /// by. NOT DERIVABLE FROM `under`: a facet's middle is a cell's
    /// corner, so the facet leaves the cell a four way tie.
    cell: Option<Cell>,
    /// The art found beside the level, as a decal's source spells it.
    art: Vec<String>,
    /// The art a click would lay, if any. Set by choosing a file, and
    /// cleared by the click that spends it.
    placing: Option<usize>,
    /// The decal a click selected, by its index among the level's.
    decal: Option<usize>,
    haul: Option<Haul>,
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
        let art = path.as_deref().map(art_beside).unwrap_or_default();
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
            cell: None,
            art,
            placing: None,
            decal: None,
            haul: None,
            posts: true,
            selected: None,
            taken: None,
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
            spots: image.spots,
            width: size[0],
            height: size[1],
        });
    }

    /// What the picture holds at `pos`, if the picture reaches there.
    fn pixel_at(&self, rect: egui::Rect, pos: egui::Pos2) -> Option<usize> {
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
        Some(y * shot.width + x)
    }

    fn pick_at(&self, rect: egui::Rect, pos: egui::Pos2) -> Option<Pick> {
        let at = self.pixel_at(rect, pos)?;
        self.shot.as_ref()?.picks.get(at).copied().flatten()
    }

    /// The cell under the pointer, from where the ray actually landed.
    fn cell_at(&self, rect: egui::Rect, pos: egui::Pos2) -> Option<Cell> {
        let at = self.pixel_at(rect, pos)?;
        let (x, y) = self.shot.as_ref()?.spots.get(at).copied().flatten()?;
        Some(lattice::cell_at(f64::from(x), f64::from(y)))
    }

    fn commit_run(&mut self) {
        let plan = match plan(&self.run) {
            Ok(plan) => plan,
            Err(e) => {
                self.status = e;
                return;
            }
        };
        // ALL OR NOTHING. A fence is its rail and its posts together,
        // and half of one left on the course after a refusal is a
        // worse state than the one the click started from.
        let before = self.level.pipes().len();
        for pipe in plan {
            if let Err(e) = self.level.add_pipe(pipe) {
                while self.level.pipes().len() > before {
                    self.level.remove_pipe(before);
                }
                self.status = e;
                return;
            }
        }
        let laid = self.level.pipes().len() - before;
        self.status = format!("laid {laid} run(s) from {} anchors", self.run.len());
        self.run.clear();
        self.taken = None;
        self.dirty = true;
        self.redraw();
    }

    fn discard_run(&mut self) {
        self.run.clear();
        // PUT BACK WHAT EDIT TOOK. Editing pulls a run off the course
        // so there is one copy of it and not two; discarding then has
        // to undo that, or the rail is simply gone.
        if let Some(pipe) = self.taken.take() {
            match self.level.add_pipe(pipe) {
                Ok(()) => {
                    self.status = "put the run back as it was".into();
                    self.redraw();
                }
                Err(e) => self.status = e,
            }
        } else {
            self.status = "discarded".into();
        }
    }

    fn delete_selected(&mut self) {
        let Some(i) = self.selected.take() else {
            return;
        };
        match self.level.remove_pipe(i) {
            Some(pipe) => {
                self.status = format!("removed run {i}, {} anchors", pipe.anchors().len());
                self.dirty = true;
                self.redraw();
            }
            None => self.status = "that run is gone already".into(),
        }
    }

    /// Pull the selected run onto the bench to work on.
    ///
    /// IT COMES OFF THE COURSE WHILE IT IS BEING EDITED, so there is
    /// one copy of it rather than two, and `Discard` puts it back. Its
    /// anchors arrive exactly as they were stored, feet included:
    /// there is no second representation of a post to translate into.
    ///
    /// ITS POSTS COME BACK AS POSTS. A foot and the anchor over it are
    /// one post on the bench, so committing writes back the pair it was
    /// read from rather than a second foot beside the first.
    fn edit_selected(&mut self) {
        let Some(i) = self.selected.take() else {
            return;
        };
        let Some(pipe) = self.level.remove_pipe(i) else {
            self.status = "that run is gone already".into();
            return;
        };
        self.run = unplan(pipe.anchors());
        self.taken = Some(pipe);
        self.status = format!(
            "editing a run of {} anchors; commit to put it back",
            self.run.len()
        );
        self.dirty = true;
        self.redraw();
    }

    fn save(&mut self) {
        let Some(path) = self.path.clone() else {
            self.status = "no path to save to: this level was not opened from a file".into();
            return;
        };
        match std::fs::write(&path, format::write(&self.level)) {
            Ok(()) => {
                self.dirty = false;
                self.status = format!("wrote {}", path.display());
            }
            Err(e) => self.status = format!("{}: {e}", path.display()),
        }
    }
}

/// An anchor as the bench holds it: a facet, and whether it stands on
/// a post.
///
/// NOT AN `Anchor`, DELIBERATELY. A post is two anchors on one facet,
/// and a bench that held raw anchors let the hand write one of them
/// without the other: an end turned into a foot and nothing left over
/// it is a rail that starts on the ground, which is the very thing a
/// post is there to prevent. Asking for the post and letting `plan`
/// write both halves makes that state unreachable.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
struct Lay {
    facet: Corner,
    post: bool,
}

impl Lay {
    fn foot(&self) -> Anchor {
        Anchor::foot(self.facet.row, self.facet.k)
    }

    fn rail(&self) -> Anchor {
        Anchor::at(self.facet.row, self.facet.k)
    }
}

/// The runs the anchors on the bench are written as.
///
/// A POST IS A LEG AND NOT A CASE. A foot sits on the ground where
/// every other anchor rides over it, so the leg from a facet's
/// foot to its ordinary anchor IS the post, and the caster needs
/// no cap, elbow or end detection to draw one. That is why a lone
/// foot is useless: it gives a rail that dives into the ground
/// instead of a rail standing on something.
///
/// A BEND'S POST IS ITS OWN RUN, sharing the bend's anchor. Written
/// into the main run it would read `.. B Bf B ..`, which drops the
/// rail to the ground at the bend and lifts it again. Two runs
/// meeting at one anchor draw as one piece, so the separate run
/// costs nothing and says what it means.
fn plan(run: &[Lay]) -> Result<Vec<Pipe>, String> {
    if run.is_empty() {
        return Err("a run needs at least one anchor".into());
    }
    // A POST ON ITS OWN IS A WHOLE RUN. It is two anchors on one facet,
    // which is all a leg needs, and it is how a bend's post is stored:
    // editing one brings back a single anchor, and refusing to put it
    // back would make a bend post a thing the window can delete but
    // never lay.
    if run.len() == 1 {
        return if run[0].post {
            Ok(vec![Pipe::new(vec![run[0].foot(), run[0].rail()])?])
        } else {
            Err("one anchor with no post under it draws nothing".into())
        };
    }

    let mut main: Vec<Anchor> = Vec::new();
    let mut posts: Vec<Pipe> = Vec::new();
    for (i, lay) in run.iter().enumerate() {
        let first = i == 0;
        let last = i == run.len() - 1;
        if lay.post && first {
            main.push(lay.foot());
        }
        main.push(lay.rail());
        if lay.post && last {
            main.push(lay.foot());
        }
        // A BEND'S POST IS A RUN OF ITS OWN. Written into the main run
        // it would read `B Bf B`, dropping the rail to the ground at
        // the bend and lifting it again. Two runs meeting at one
        // anchor draw as a single piece, so the separate run costs
        // nothing and says what it means.
        if lay.post && !first && !last {
            posts.push(Pipe::new(vec![lay.foot(), lay.rail()])?);
        }
    }

    let mut out = vec![Pipe::new(main)?];
    out.extend(posts);
    Ok(out)
}

/// Read a stored run back onto the bench.
///
/// A FOOT AND THE ANCHOR BESIDE IT ARE ONE POST, at either end of the
/// run, so they come back as the one thing the hand asked for. Anything
/// that does not pair up is taken as a plain anchor, which keeps a run
/// written by hand in some other shape editable rather than refused.
fn unplan(anchors: &[Anchor]) -> Vec<Lay> {
    let mut out = Vec::new();
    let mut i = 0;
    while i < anchors.len() {
        let a = anchors[i];
        let pair = anchors
            .get(i + 1)
            .filter(|b| b.facet == a.facet && b.foot != a.foot);
        match pair {
            Some(_) => {
                out.push(Lay {
                    facet: a.facet,
                    post: true,
                });
                i += 2;
            }
            None => {
                out.push(Lay {
                    facet: a.facet,
                    post: a.foot,
                });
                i += 1;
            }
        }
    }
    out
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
                        "Writes the level from the model. The comment block \
                         above each section is kept as the file had it, so a \
                         level nobody edited is saved back unchanged. A \
                         comment among the data lines is not kept: those \
                         lines are rebuilt.",
                    );
                if save.clicked() {
                    self.save();
                }
                ui.separator();
                ui.selectable_value(&mut self.mode, Mode::Rails, "Rails");
                ui.selectable_value(&mut self.mode, Mode::Terrain, "Terrain");
                ui.selectable_value(&mut self.mode, Mode::Decals, "Decals");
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
                Mode::Decals => self.decal_tools(ui),
            });
    }

    fn decal_tools(&mut self, ui: &mut egui::Ui) {
        ui.heading("Decals");
        ui.label(
            "Pick art, then click the ground to lay it. Click a decal to \
             select it, and drag to move it a cell at a time.",
        );
        ui.separator();

        if self.art.is_empty() {
            ui.label("No art beside this level. A decal's source is read next to the level file, so its art belongs in an art/ directory there.");
            return;
        }

        ui.label("lay:");
        let mut lay = None;
        for (i, source) in self.art.iter().enumerate() {
            if ui
                .selectable_label(self.placing == Some(i), source.as_str())
                .clicked()
            {
                lay = Some(i);
            }
        }
        if let Some(i) = lay {
            // A SECOND CLICK PUTS IT BACK DOWN. Choosing art arms the
            // next click on the ground, and there has to be a way to
            // disarm it that is not laying one somewhere to delete it.
            self.placing = (self.placing != Some(i)).then_some(i);
            self.status = match self.placing {
                Some(i) => format!("click the ground to lay {}", self.art[i]),
                None => "nothing to lay".into(),
            };
        }
        ui.separator();

        let count = self.level.decals().len();
        ui.label(format!("{count} on this level:"));
        let mut pick = None;
        for i in 0..count {
            let decal = &self.level.decals()[i];
            let at = decal.origin();
            let (w, h) = decal.span();
            let text = format!("{i}: {} at {},{} {w}x{h}", decal.source(), at.row, at.col);
            if ui.selectable_label(self.decal == Some(i), text).clicked() {
                pick = Some(i);
            }
        }
        if let Some(i) = pick {
            self.decal = (self.decal != Some(i)).then_some(i);
        }

        let Some(i) = self.decal else {
            return;
        };
        // READ WHAT IS THERE, change it, write it back. The widgets
        // need a &mut the level cannot lend while `decals()` is
        // borrowed for the list above.
        let Some(decal) = self.level.decals().get(i) else {
            self.decal = None;
            return;
        };
        let (mut row, mut col) = (decal.origin().row, decal.origin().col);
        let (mut wide, mut tall) = decal.span();
        let mut turns = decal.turns();
        let mut lit = decal.is_lit();

        ui.separator();
        ui.heading(decal.source().to_string());
        let mut touched = false;
        ui.horizontal(|ui| {
            ui.label("cell");
            touched |= ui.add(egui::DragValue::new(&mut row).speed(0.2)).changed();
            touched |= ui.add(egui::DragValue::new(&mut col).speed(0.2)).changed();
        });
        ui.horizontal(|ui| {
            ui.label("spans");
            touched |= ui
                .add(egui::DragValue::new(&mut wide).speed(0.1).range(1..=64))
                .changed();
            touched |= ui
                .add(egui::DragValue::new(&mut tall).speed(0.1).range(1..=64))
                .changed();
            ui.label("cells");
        });
        ui.horizontal(|ui| {
            ui.label("quarter turns");
            touched |= ui
                .add(egui::DragValue::new(&mut turns).speed(0.1).range(0..=3))
                .changed();
        });
        touched |= ui
            .checkbox(&mut lit, "takes the light on the ground")
            .on_hover_text(
                "Unlit art paints at full value, which is what the goal \
                 banner wants: its lettering is recolored to the winner's \
                 marble, so the ground must not darken it.",
            )
            .changed();

        if touched && let Some(d) = self.level.decal_mut(i) {
            d.set_origin(Cell { row, col });
            d.set_turns(turns);
            d.set_lit(lit);
            match d.set_span((wide, tall)) {
                Ok(()) => self.status = format!("decal {i} at {row},{col} {wide}x{tall}"),
                Err(e) => self.status = e,
            }
            self.dirty = true;
            self.redraw();
        }

        ui.separator();
        if ui.button("Delete").clicked()
            && let Some(gone) = self.level.remove_decal(i)
        {
            self.status = format!("{} taken off", gone.source());
            self.decal = None;
            self.dirty = true;
            self.redraw();
        }
    }

    fn rail_tools(&mut self, ui: &mut egui::Ui) {
        ui.heading("Rails");
        ui.label(
            "Click the ground to put an anchor in the middle of that facet. \
             Click a rail to select it.",
        );
        ui.separator();

        ui.checkbox(&mut self.posts, "new anchors stand on posts")
            .on_hover_text(
                "A post is a foot on the ground and the anchor riding over \
             it, and the leg between them is what you see. Both halves go \
             in together, because a foot on its own is a rail that starts \
             in the ground. This sets what the next click asks for; every \
             anchor below carries its own.",
            );

        ui.separator();
        ui.label(format!("laying {} anchor(s)", self.run.len()));
        let mut drop = None;
        for (i, lay) in self.run.iter_mut().enumerate() {
            ui.horizontal(|ui| {
                ui.monospace(format!("{},{}", lay.facet.row, lay.facet.k));
                ui.checkbox(&mut lay.post, "post");
                if ui.small_button("remove").clicked() {
                    drop = Some(i);
                }
            });
        }
        if let Some(i) = drop {
            self.run.remove(i);
        }
        ui.horizontal(|ui| {
            if ui
                .add_enabled(!self.run.is_empty(), egui::Button::new("Commit"))
                .clicked()
            {
                self.commit_run();
            }
            let undo = !self.run.is_empty();
            if ui
                .add_enabled(undo, egui::Button::new("Undo anchor"))
                .clicked()
            {
                self.run.pop();
            }
            if ui
                .add_enabled(undo || self.taken.is_some(), egui::Button::new("Discard"))
                .clicked()
            {
                self.discard_run();
            }
        });

        ui.separator();
        let count = self.level.pipes().len();
        ui.label(format!("{count} run(s) on the course"));
        let chosen = self.selected.filter(|i| *i < count).map(|i| {
            let spelled = self.level.pipes()[i]
                .anchors()
                .iter()
                .map(|a| {
                    format!(
                        "{},{}{}",
                        a.facet.row,
                        a.facet.k,
                        if a.foot { "f" } else { "" }
                    )
                })
                .collect::<Vec<_>>()
                .join(" ");
            (i, spelled)
        });
        match chosen {
            Some((i, spelled)) => {
                ui.monospace(format!("run {i}"));
                ui.monospace(spelled);
                ui.horizontal(|ui| {
                    if ui.button("Delete").clicked() {
                        self.delete_selected();
                    }
                    if ui
                        .add_enabled(self.run.is_empty(), egui::Button::new("Edit"))
                        .on_hover_text(
                            "Takes the run off the course and onto the bench. \
                             Discard puts it back.",
                        )
                        .clicked()
                    {
                        self.edit_selected();
                    }
                });
            }
            None => {
                self.selected = None;
                ui.label("click a rail to select it");
            }
        }

        ui.separator();
        if ui.button("Clear all rails").clicked() {
            let n = self.level.clear_pipes();
            self.status = format!("removed {n} run(s)");
            self.selected = None;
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
                    // BOTH ADDRESSES, BECAUSE THE FILE USES BOTH. A
                    // rail anchors on a FACET and a decal is placed at
                    // a CELL, and the two grids sit half a cell apart,
                    // so one readout alone is the wrong number for
                    // half the work done in here.
                    let what = match self.under {
                        Some(Pick::Top(f)) => format!("surface  facet {},{}", f.row, f.k),
                        Some(Pick::Wall(f)) => format!("skirt    facet {},{}", f.row, f.k),
                        Some(Pick::Rail(i)) => format!("rail {i}"),
                        None => "void".to_string(),
                    };
                    let cell = match self.cell {
                        Some(c) => format!("   cell {},{}", c.row, c.col),
                        None => String::new(),
                    };
                    let height = match self.under {
                        Some(Pick::Top(f) | Pick::Wall(f)) => self
                            .level
                            .facet_height(f)
                            .map(|h| format!("   h {h}"))
                            .unwrap_or_default(),
                        _ => String::new(),
                    };
                    ui.monospace(format!("{what}{cell}{height}"));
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
        self.cell = response.hover_pos().and_then(|p| self.cell_at(rect, p));
        let shift = ui.input(|i| i.modifiers.shift);
        match self.mode {
            Mode::Rails => {
                if response.clicked() {
                    match self.under {
                        Some(Pick::Top(facet)) => {
                            self.run.push(Lay {
                                facet,
                                post: self.posts,
                            });
                            self.selected = None;
                            self.status = format!("anchor at facet {},{}", facet.row, facet.k);
                        }
                        // A RAIL IS IN FRONT OF THE GROUND IT STANDS
                        // ON, and the pick buffer holds what the ray
                        // reached first, so there is no facet to take
                        // from under one. Selecting is the useful
                        // reading of a click that lands there.
                        Some(Pick::Rail(i)) => {
                            self.selected = Some(i);
                            self.status = format!("run {i} selected");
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
            Mode::Decals => {
                if response.clicked()
                    && let Some(cell) = self.cell
                {
                    match self.placing.take() {
                        Some(i) => self.lay_decal(i, cell),
                        // NOT A MISS WHEN NOTHING IS THERE. Clicking
                        // bare ground deselects, which is how a decal
                        // is let go of without a second control.
                        None => {
                            self.decal = self.decal_at(cell);
                            self.status = match self.decal {
                                Some(i) => format!("decal {i} selected"),
                                None => format!("cell {},{}", cell.row, cell.col),
                            };
                        }
                    }
                }
                if response.drag_started() {
                    self.haul = match (self.decal, self.cell) {
                        (Some(i), Some(from)) => self.level.decals().get(i).map(|d| Haul {
                            from,
                            was: d.origin(),
                        }),
                        _ => None,
                    };
                }
                if response.dragged()
                    && let (Some(haul), Some(i), Some(now)) =
                        (self.haul.as_ref(), self.decal, self.cell)
                {
                    let want = Cell {
                        row: haul.was.row + (now.row - haul.from.row),
                        col: haul.was.col + (now.col - haul.from.col),
                    };
                    // ONLY WHEN IT MOVED, for the reason the terrain
                    // drag gives: a drag reports every frame, and a
                    // redraw that comes out identical is a third of a
                    // second of the worker spent on nothing.
                    if self.level.decals().get(i).map(Decal::origin) != Some(want) {
                        if let Some(d) = self.level.decal_mut(i) {
                            d.set_origin(want);
                        }
                        self.status = format!("decal {i} at {},{}", want.row, want.col);
                        self.dirty = true;
                        self.redraw();
                    }
                }
                if response.drag_stopped() {
                    self.haul = None;
                }
            }
        }
    }

    /// Lay a new decal of `self.art[i]` with its near corner at `cell`.
    fn lay_decal(&mut self, i: usize, cell: Cell) {
        let Some(source) = self.art.get(i).cloned() else {
            return;
        };
        let Some(dir) = self.path.as_deref().and_then(Path::parent) else {
            self.status =
                "a decal's art is read beside the level, and this level has no path".into();
            return;
        };
        let art = match level_editor_art::load(&dir.join(&source)) {
            Ok(art) => art,
            Err(e) => {
                self.status = e;
                return;
            }
        };
        // ONE CELL TO A SIDE, because a span the art's own shape chose
        // would be a guess at a scale only the course knows: the goal
        // banner's art is 8 cells wide and the arrow beside it is 5,
        // and both are the same handful of pixels. Starting at 1x1
        // puts something visible under the pointer that the panel's
        // span can then be opened out to fit.
        match Decal::new(source.clone(), art, cell, (1, 1)) {
            Ok(decal) => {
                self.level.add_decal(decal);
                self.decal = Some(self.level.decals().len() - 1);
                self.status = format!("{source} laid at {},{}", cell.row, cell.col);
                self.dirty = true;
                self.redraw();
            }
            Err(e) => self.status = e,
        }
    }

    fn decal_at(&self, cell: Cell) -> Option<usize> {
        decal_at(self.level.decals(), cell)
    }
}

/// Which decal covers `cell`, the last laid winning.
///
/// LAST WINS BECAUSE LAST PAINTS. `decal::paint` lays them in order, so
/// where two overlap, the one a click appears to land on is the one
/// drawn over the other. Taking the first match instead would hand back
/// a decal the picture does not show at that cell.
fn decal_at(decals: &[Decal], cell: Cell) -> Option<usize> {
    let (x, y) = lattice::cell_world(cell);
    decals
        .iter()
        .enumerate()
        .rev()
        .find(|(_, d)| {
            let (ox, oy) = lattice::cell_world(d.origin());
            let (w, h) = d.span();
            (ox..ox + w as i32).contains(&x) && (oy..oy + h as i32).contains(&y)
        })
        .map(|(i, _)| i)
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

    // THE CELL READOUT, CHECKED WHERE IT IS KNOWN. The GOAL decal is
    // laid at a cell read off the arcade's map by hand, and the art
    // under its middle has to come back as a cell inside its span. A
    // readout that is half a cell out answers a neighbor here, which
    // is the whole failure this guards: a decal placed from it would
    // be laid half a cell off and look almost right.
    if let Some(decal) = level.decals().first() {
        let origin = decal.origin();
        let (wide, tall) = decal.span();
        let mut inside = 0u32;
        for (at, spot) in image.spots.iter().enumerate() {
            let Some((x, y)) = spot else { continue };
            if !matches!(image.picks[at], Some(Pick::Top(_))) {
                continue;
            }
            let c = lattice::cell_at(f64::from(*x), f64::from(*y));
            let dr = c.row - origin.row;
            let dc = c.col - origin.col;
            if (0..tall as i32).contains(&dr) && (0..wide as i32).contains(&dc) {
                inside += 1;
            }
        }
        println!(
            "decal at cell {},{} spanning {wide}x{tall}: {inside} surface pixels resolve inside it",
            origin.row, origin.col
        );
    }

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

#[cfg(test)]
mod tests {
    use super::{Lay, Path, art_beside, decal_at, plan, unplan};
    use level_editor_core::decal::{Art, Decal};
    use level_editor_core::lattice::{Cell, Corner};
    use level_editor_core::pipe::{Anchor, Pipe};

    fn decal(row: i32, col: i32, wide: u32, tall: u32) -> Decal {
        let art = Art::new(1, 1, vec![255; 4]).unwrap();
        Decal::new("a.png", art, Cell { row, col }, (wide, tall)).unwrap()
    }

    fn lay(row: i32, k: i32, post: bool) -> Lay {
        Lay {
            facet: Corner { row, k },
            post,
        }
    }

    /// How a run reads, in the spelling the level file uses.
    fn spell(run: &[Anchor]) -> String {
        run.iter()
            .map(|a| {
                format!(
                    "{},{}{}",
                    a.facet.row,
                    a.facet.k,
                    if a.foot { "f" } else { "" }
                )
            })
            .collect::<Vec<_>>()
            .join(" ")
    }

    fn spelled(run: &[Lay]) -> Vec<String> {
        plan(run)
            .expect("a plan")
            .iter()
            .map(|p| spell(p.anchors()))
            .collect()
    }

    /// THE FENCE THE WINDOW COULD NOT PUT BACK. Two anchors, a post
    /// under each, is the commonest shape on the course and the one
    /// this is written from: `32,8f 32,8 36,6 36,6f` in the practice
    /// race. A post is the FOOT AND THE ANCHOR OVER IT, so each end
    /// contributes two anchors and not one.
    #[test]
    fn two_posted_anchors_give_the_shape_the_course_uses() {
        let run = [lay(32, 8, true), lay(36, 6, true)];
        assert_eq!(spelled(&run), vec!["32,8f 32,8 36,6 36,6f"]);
    }

    /// AN ANCHOR WITHOUT A POST CONTRIBUTES ONE ANCHOR. With no post
    /// asked for anywhere, the run is exactly the facets clicked.
    #[test]
    fn a_run_without_posts_is_what_was_clicked() {
        let run = [lay(16, 5, false), lay(20, 7, false), lay(24, 5, false)];
        assert_eq!(spelled(&run), vec!["16,5 20,7 24,5"]);
    }

    /// A BEND'S POST IS A RUN OF ITS OWN, because written into the main
    /// run it would read `B Bf B` and drop the rail to the ground at
    /// the bend. Two runs sharing an anchor draw as one piece.
    #[test]
    fn a_bend_gets_a_post_of_its_own() {
        let run = [lay(16, 5, true), lay(20, 7, true), lay(24, 5, true)];
        assert_eq!(
            spelled(&run),
            vec!["16,5f 16,5 20,7 24,5 24,5f", "20,7f 20,7"]
        );
    }

    /// A POST IS A WHOLE RUN BY ITSELF: two anchors on one facet is all
    /// a leg needs. This is how a bend's post is stored, so editing one
    /// brings back a single anchor, and refusing it would make a bend
    /// post something the window can delete but never lay again.
    #[test]
    fn a_lone_post_is_a_run() {
        assert_eq!(spelled(&[lay(20, 7, true)]), vec!["20,7f 20,7"]);
        assert!(
            plan(&[lay(20, 7, false)]).is_err(),
            "one anchor with nothing under it drew something"
        );
        assert!(plan(&[]).is_err(), "an empty bench drew something");
    }

    /// WHAT COMES BACK IS WHAT WENT IN. Editing reads a stored run onto
    /// the bench, and committing writes it out again: a fence that has
    /// been picked up and put down unchanged has to be the same fence,
    /// or every edit quietly rewrites its posts.
    #[test]
    fn a_run_survives_the_trip_to_the_bench_and_back() {
        for spelling in [
            "32,8f 32,8 36,6 36,6f",
            "16,5f 16,5 20,7 24,5 24,5f",
            "20,7f 20,7",
            "16,5 20,7 24,5",
        ] {
            let anchors: Vec<Anchor> = spelling
                .split(' ')
                .map(|word| {
                    let foot = word.ends_with('f');
                    let (row, k) = word.trim_end_matches('f').split_once(',').expect("a pair");
                    let (row, k) = (row.parse().expect("a row"), k.parse().expect("a k"));
                    if foot {
                        Anchor::foot(row, k)
                    } else {
                        Anchor::at(row, k)
                    }
                })
                .collect();
            Pipe::new(anchors.clone()).expect("a rail to start from");
            assert_eq!(
                spelled(&unplan(&anchors))[0],
                spelling,
                "a round trip changed the run"
            );
        }
    }

    /// A FOOT AND THE ANCHOR BESIDE IT ARE ONE POST, which is what the
    /// bench holds. Reading them back as two anchors is what let an end
    /// be turned into a bare foot, giving a rail that starts in the
    /// ground with no post under it at all.
    #[test]
    fn a_stored_post_reads_back_as_one_anchor() {
        let anchors = [
            Anchor::foot(32, 8),
            Anchor::at(32, 8),
            Anchor::at(36, 6),
            Anchor::foot(36, 6),
        ];
        assert_eq!(
            unplan(&anchors),
            vec![lay(32, 8, true), lay(36, 6, true)],
            "a stored post did not read back as a post"
        );
    }

    #[test]
    fn a_click_inside_a_decal_names_it() {
        let laid = [decal(10, 3, 4, 2)];
        // Its box runs from the origin cell over four cells of world
        // x and two of world y, so a cell a little way in is inside.
        assert_eq!(decal_at(&laid, Cell { row: 10, col: 3 }), Some(0));
        assert_eq!(decal_at(&laid, Cell { row: 12, col: 2 }), Some(0));
    }

    #[test]
    fn a_click_outside_every_decal_names_none() {
        // The whole point of a miss: clicking bare ground has to let
        // go of the selection rather than keep the last decal held.
        let laid = [decal(10, 3, 4, 2)];
        assert_eq!(decal_at(&laid, Cell { row: 40, col: 3 }), None);
        assert_eq!(decal_at(&laid, Cell { row: 10, col: 9 }), None);
    }

    #[test]
    fn where_two_decals_overlap_the_later_one_is_picked() {
        // THE ONE THE PICTURE SHOWS. `paint` lays them in order, so at
        // a shared cell the second is what was drawn, and handing back
        // the first would select a decal that is not visible there.
        let laid = [decal(10, 3, 4, 2), decal(10, 3, 4, 2)];
        assert_eq!(decal_at(&laid, Cell { row: 10, col: 3 }), Some(1));
    }

    #[test]
    fn art_is_found_beside_the_level_and_named_as_a_source_spells_it() {
        let dir = std::env::temp_dir().join(format!("sis-art-{}", std::process::id()));
        let art = dir.join("art");
        std::fs::create_dir_all(&art).unwrap();
        std::fs::write(art.join("sign.png"), b"").unwrap();
        std::fs::write(art.join("GOAL.PNG"), b"").unwrap();
        std::fs::write(art.join("notes.txt"), b"").unwrap();
        let found = art_beside(&dir.join("a.level"));
        std::fs::remove_dir_all(&dir).unwrap();
        // Sorted, prefixed the way a decal line spells a source, and
        // without the file that is not art.
        assert_eq!(found, vec!["art/GOAL.PNG", "art/sign.png"]);
    }

    #[test]
    fn a_level_with_no_art_beside_it_offers_nothing() {
        assert!(art_beside(Path::new("/nowhere/at/all/a.level")).is_empty());
    }
}
