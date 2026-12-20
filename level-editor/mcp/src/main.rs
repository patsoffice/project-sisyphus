//! `level-editor-mcp`: an MCP server over stdio for authoring a level.
//!
//! Headless by design. The primitives are being found by driving them
//! rather than designed up front, so this surface is expected to grow
//! and change; see `docs/level-editor.md`.

use clap::Parser;
use level_editor_mcp::server::LevelServer;
use rmcp::ServiceExt;

#[derive(Parser)]
#[command(about = "MCP server for authoring a Marble Madness level over stdio")]
struct Args {}

#[tokio::main(flavor = "current_thread")]
async fn main() -> Result<(), Box<dyn std::error::Error>> {
    let _args = Args::parse();
    let service = LevelServer::new().serve(rmcp::transport::stdio()).await?;
    service.waiting().await?;
    Ok(())
}
