//! The render, off the UI thread.
//!
//! A DRAFT OF THE WHOLE COURSE COSTS ABOUT A THIRD OF A SECOND, which
//! is far too long to spend inside a frame and short enough that the
//! answer is worth waiting for. So the window asks for a picture and
//! goes on drawing; the picture arrives a few frames later and the
//! window swaps it in.
//!
//! ONE JOB AT A TIME, AND THE LAST ASK WINS. A drag asks on every
//! frame it moves. Queueing those would render a sequence the user has
//! already dragged past, each one late by the whole backlog, so a
//! request made while the worker is busy replaces the one waiting
//! rather than joining it.

use std::sync::mpsc;
use std::thread;

use eframe::egui;

use level_editor_core::level::Level;
use level_editor_core::raycast::{self, Image, Options};

struct Job {
    level: Level,
    opts: Options,
}

/// Hands a level to a worker thread and takes the picture back.
pub struct Renderer {
    jobs: mpsc::Sender<Job>,
    done: mpsc::Receiver<Image>,
    /// The ask that has not been sent yet, because the worker is busy.
    want: Option<Job>,
    in_flight: bool,
}

impl Renderer {
    pub fn new(ctx: egui::Context) -> Self {
        let (send_job, take_job) = mpsc::channel::<Job>();
        let (send_done, take_done) = mpsc::channel::<Image>();
        thread::spawn(move || {
            for job in take_job {
                let image = raycast::render(&job.level, &job.opts);
                if send_done.send(image).is_err() {
                    break;
                }
                // The window is idle between frames, so without this
                // the picture sits in the channel until something else
                // happens to wake it.
                ctx.request_repaint();
            }
        });
        Self {
            jobs: send_job,
            done: take_done,
            want: None,
            in_flight: false,
        }
    }

    /// Ask for a picture of `level` as it stands now.
    pub fn request(&mut self, level: &Level, opts: &Options) {
        self.want = Some(Job {
            level: level.clone(),
            opts: *opts,
        });
        self.pump();
    }

    /// The newest finished picture, if one arrived since the last call.
    pub fn poll(&mut self) -> Option<Image> {
        let mut latest = None;
        while let Ok(image) = self.done.try_recv() {
            self.in_flight = false;
            latest = Some(image);
        }
        self.pump();
        latest
    }

    pub fn busy(&self) -> bool {
        self.in_flight || self.want.is_some()
    }

    fn pump(&mut self) {
        if self.in_flight {
            return;
        }
        if let Some(job) = self.want.take()
            && self.jobs.send(job).is_ok()
        {
            self.in_flight = true;
        }
    }
}
