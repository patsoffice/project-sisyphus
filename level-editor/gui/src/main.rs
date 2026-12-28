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
    /// Stand a committed run on posts: a foot under each end and each
    /// bend.
    posts: bool,
    /// The run a click selected, by its index among the level's.
    selected: Option<usize>,
    /// What `Edit` pulled off the course, so `Discard` can put it back.
    taken: Option<Pipe>,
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
        let plan = match plan(&self.run, self.posts) {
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
    /// AND POSTS GOES OFF WITH IT. The run already carries its own
    /// feet, and a bend's post is a separate run still on the course,
    /// so committing with posts on would stand a second one beside it.
    fn edit_selected(&mut self) {
        let Some(i) = self.selected.take() else {
            return;
        };
        let Some(pipe) = self.level.remove_pipe(i) else {
            self.status = "that run is gone already".into();
            return;
        };
        self.run = pipe.anchors().to_vec();
        self.taken = Some(pipe);
        self.posts = false;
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
                self.status = format!("wrote {}, as the writer spells it", path.display());
            }
            Err(e) => self.status = format!("{}: {e}", path.display()),
        }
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
fn plan(run: &[Anchor], posts: bool) -> Result<Vec<Pipe>, String> {
    // TWO, BECAUSE A LEG NEEDS TWO ENDS. One anchor with posts on
    // comes out `Af A Af`, which draws the same post twice and no rail
    // at all.
    if run.len() < 2 {
        return Err("a run needs at least two anchors".into());
    }
    let mut main: Vec<Anchor> = Vec::new();
    let (first, last) = (run[0], run[run.len() - 1]);
    // ONLY WHERE THERE IS NOT ONE ALREADY. An end the hand has
    // already made a foot would otherwise get a second one beside
    // it, and two equal anchors in a row have no direction.
    if posts && !first.foot {
        main.push(Anchor::foot(first.facet.row, first.facet.k));
    }
    main.extend(run.iter().copied());
    if posts && !last.foot {
        main.push(Anchor::foot(last.facet.row, last.facet.k));
    }

    let mut out = vec![Pipe::new(main)?];
    if posts && run.len() >= 3 {
        for bend in &run[1..run.len() - 1] {
            if bend.foot {
                continue;
            }
            // ALREADY STANDING ON ONE. A facet carrying a foot anywhere
            // in this run has its post written there already, and a
            // second would be the same two anchors over again. This is
            // the shape an edited fence comes back in: its end posts
            // are inside the run, so its second anchor reads as a bend.
            if run.iter().any(|a| a.foot && a.facet == bend.facet) {
                continue;
            }
            out.push(Pipe::new(vec![
                Anchor::foot(bend.facet.row, bend.facet.k),
                *bend,
            ])?);
        }
    }
    Ok(out)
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
             Click a rail to select it.",
        );
        ui.separator();

        ui.checkbox(&mut self.posts, "stand it on posts")
            .on_hover_text(
                "A foot sits on the ground where every other anchor rides over \
             it, so the leg into a foot is the post. This puts one under \
             each end and each bend, which is what the arcade's fences have. \
             A foot on its own is not a post: it gives a rail that dives \
             into the ground.",
            );

        ui.separator();
        ui.label(format!("laying {} anchor(s)", self.run.len()));
        let mut drop = None;
        for (i, a) in self.run.iter_mut().enumerate() {
            ui.horizontal(|ui| {
                ui.monospace(format!("{},{}", a.facet.row, a.facet.k));
                ui.checkbox(&mut a.foot, "foot");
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
                .add_enabled(self.run.len() >= 2, egui::Button::new("Commit"))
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
                            self.run.push(Anchor::at(facet.row, facet.k));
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

#[cfg(test)]
mod tests {
    use super::plan;
    use level_editor_core::pipe::Anchor;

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

    fn spelled(run: &[Anchor], posts: bool) -> Vec<String> {
        plan(run, posts)
            .expect("a plan")
            .iter()
            .map(|p| spell(p.anchors()))
            .collect()
    }

    /// WITHOUT POSTS, WHAT WAS CLICKED IS WHAT IS LAID. The option adds
    /// anchors, so with it off there is nothing to add and the run has
    /// to come through untouched.
    #[test]
    fn a_run_without_posts_is_what_was_clicked() {
        let run = [Anchor::at(16, 5), Anchor::at(20, 7), Anchor::at(24, 5)];
        assert_eq!(spelled(&run, false), vec!["16,5 20,7 24,5"]);
    }

    /// A POST IS A FOOT PLUS THE ANCHOR OVER IT. A foot on its own is
    /// an anchor sitting on the ground, so a run that holds one and
    /// nothing above it is a rail diving into the ground rather than a
    /// rail standing on a post. Both ends need the pair.
    #[test]
    fn posts_put_a_foot_under_each_end() {
        let run = [Anchor::at(16, 5), Anchor::at(24, 5)];
        assert_eq!(spelled(&run, true), vec!["16,5f 16,5 24,5 24,5f"]);
    }

    /// A BEND'S POST IS A RUN OF ITS OWN, because written into the
    /// main run it would read `B Bf B` and drop the rail to the ground
    /// at the bend. Two runs sharing an anchor draw as one piece.
    #[test]
    fn a_bend_gets_a_post_of_its_own() {
        let run = [Anchor::at(16, 5), Anchor::at(20, 7), Anchor::at(24, 5)];
        assert_eq!(
            spelled(&run, true),
            vec!["16,5f 16,5 20,7 24,5 24,5f", "20,7f 20,7"]
        );
    }

    /// TWO EQUAL ANCHORS IN A ROW HAVE NO DIRECTION, so an end that is
    /// already a foot must not get another one beside it. This is the
    /// shape an edited fence comes back in: it carries the feet it was
    /// committed with.
    #[test]
    fn a_foot_already_there_is_not_doubled() {
        let run = [Anchor::foot(16, 5), Anchor::at(16, 5), Anchor::at(24, 5)];
        assert_eq!(spelled(&run, true), vec!["16,5f 16,5 24,5 24,5f"]);
    }

    /// A run of one anchor is refused rather than half laid.
    #[test]
    fn a_run_too_short_to_draw_is_refused() {
        assert!(plan(&[Anchor::at(16, 5)], true).is_err());
        assert!(plan(&[], true).is_err());
    }
}
