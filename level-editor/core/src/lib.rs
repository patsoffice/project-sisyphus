//! The level editor's engine.
//!
//! Headless and dependency-free: the CLI and the MCP server are thin
//! shells over this, the way phosphor's MCP crate is a shell over its
//! debugger engine. Everything here is a synchronous call, so neither
//! shell has to own any state the other cannot see.
//!
//! What it does NOT know, deliberately, is anything that is still
//! moving in the port: no ROM addresses, no classifier behavior, no
//! strip and stream encoding. The lattice is parameters, not
//! constants. See `docs/level-editor.md`.

pub mod lattice;

pub mod level;

pub mod decal;

pub mod pipe;

pub mod enemy;

pub mod render;

pub mod format;

pub mod png;

pub mod raycast;

pub mod shapes;
