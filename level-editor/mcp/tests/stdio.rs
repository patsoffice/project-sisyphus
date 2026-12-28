//! Drive the server over real stdio, the way a client does.
//!
//! Calling the handler methods directly would test the engine twice
//! and the protocol never. This spawns the binary, speaks JSON-RPC at
//! it, and asserts on what comes back, so a tool that fails to
//! register or a schema that fails to derive is caught here rather
//! than by a client refusing to list it.

use std::io::{BufRead, BufReader, Write};
use std::process::{Child, ChildStdin, ChildStdout, Command, Stdio};

struct Server {
    child: Child,
    stdin: ChildStdin,
    stdout: BufReader<ChildStdout>,
    next_id: i64,
}

impl Server {
    fn start() -> Self {
        let mut child = Command::new(env!("CARGO_BIN_EXE_level-editor-mcp"))
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::null())
            .spawn()
            .expect("spawn level-editor-mcp");
        let stdin = child.stdin.take().unwrap();
        let stdout = BufReader::new(child.stdout.take().unwrap());
        let mut server = Self {
            child,
            stdin,
            stdout,
            next_id: 1,
        };
        server.handshake();
        server
    }

    fn send(&mut self, line: &str) {
        writeln!(self.stdin, "{line}").unwrap();
        self.stdin.flush().unwrap();
    }

    fn recv(&mut self) -> serde_json::Value {
        let mut line = String::new();
        self.stdout.read_line(&mut line).expect("read a reply");
        assert!(!line.is_empty(), "server closed stdout");
        serde_json::from_str(&line).expect("reply is JSON")
    }

    fn handshake(&mut self) {
        self.send(
            r#"{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"test","version":"0"}}}"#,
        );
        let reply = self.recv();
        assert!(reply["result"].is_object(), "initialize failed: {reply}");
        self.send(r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#);
    }

    fn call(&mut self, tool: &str, args: serde_json::Value) -> serde_json::Value {
        let id = self.next_id;
        self.next_id += 1;
        let req = serde_json::json!({
            "jsonrpc": "2.0",
            "id": id,
            "method": "tools/call",
            "params": {"name": tool, "arguments": args},
        });
        self.send(&req.to_string());
        self.recv()
    }

    /// A tool's reply, parsed back from the JSON text it returns.
    fn call_ok(&mut self, tool: &str, args: serde_json::Value) -> serde_json::Value {
        let reply = self.call(tool, args);
        assert!(
            reply.get("error").is_none(),
            "{tool} errored: {}",
            reply["error"]
        );
        let text = reply["result"]["content"][0]["text"]
            .as_str()
            .unwrap_or_else(|| panic!("{tool} returned no text: {reply}"));
        serde_json::from_str(text).expect("tool text is JSON")
    }

    fn list_tools(&mut self) -> Vec<String> {
        let id = self.next_id;
        self.next_id += 1;
        self.send(&format!(
            r#"{{"jsonrpc":"2.0","id":{id},"method":"tools/list","params":{{}}}}"#
        ));
        let reply = self.recv();
        reply["result"]["tools"]
            .as_array()
            .expect("a tools array")
            .iter()
            .map(|t| t["name"].as_str().unwrap().to_string())
            .collect()
    }
}

impl Drop for Server {
    fn drop(&mut self) {
        let _ = self.child.kill();
        let _ = self.child.wait();
    }
}

#[test]
fn every_tool_registers() {
    // The exact list, not a subset: a tool added without a test here
    // should fail this and get one, and a tool quietly lost should
    // fail it too.
    let mut s = Server::start();
    let mut tools = s.list_tools();
    tools.sort();
    assert_eq!(
        tools,
        vec![
            "add_rail".to_string(),
            "cell_at".to_string(),
            "clear_rails".to_string(),
            "connect".to_string(),
            "draw_rail".to_string(),
            "fill_cells".to_string(),
            "get_heights".to_string(),
            "lattice_info".to_string(),
            "load".to_string(),
            "mirror".to_string(),
            "new_level".to_string(),
            "ramp".to_string(),
            "render".to_string(),
            "render_image".to_string(),
            "rim".to_string(),
            "ring".to_string(),
            "save".to_string(),
            "set_cells".to_string(),
            "set_heights".to_string(),
            "undo".to_string(),
        ]
    );
}

#[test]
fn a_new_level_reports_the_painters_own_counts() {
    let mut s = Server::start();
    // Level 1's height. 160 rows alternating 22 and 21 cells.
    let info = s.call_ok("new_level", serde_json::json!({"rows": 160}));
    assert_eq!(info["cells"], 3440);
    assert_eq!(info["corners"], 3643);
    assert_eq!(info["void_cells"], 3440, "a new level is entirely void");
    assert_eq!(info["solid_cells"], 0);
    assert_eq!(info["edge_cells"], 0);
    // Corner rows overhang the cells by one at each end.
    assert_eq!(info["first_corner_row"], -1);
    assert_eq!(info["last_corner_row"], 160);
}

#[test]
fn setting_a_shared_corner_moves_both_cells() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 16}));

    let cell = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 5}));
    assert_eq!(cell["occupied"], false);
    // The east corner of (4,5) is the west corner of (4,6). East is
    // word +$2 and west is +$6, which the painter fixes: see
    // `each_word_is_the_corner_the_painter_writes_there`.
    let east = &cell["corners"][1];
    assert_eq!(east["word"], "+$2 east");

    s.call_ok(
        "set_heights",
        serde_json::json!({"corners": [
            {"row": east["row"], "k": east["k"], "height": 300}
        ]}),
    );

    let again = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 5}));
    assert_eq!(again["heights"][1], 300);
    assert_eq!(again["occupied"], true);
    let neighbor = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 6}));
    assert_eq!(neighbor["heights"][3], 300, "the shared corner is its west");
}

#[test]
fn get_heights_reports_rows_by_increasing_k() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 8}));
    s.call_ok(
        "set_heights",
        serde_json::json!({"corners": [{"row": 2, "k": 3, "height": 777}]}),
    );
    let rows = s.call_ok("get_heights", serde_json::json!({"from_row": 2, "rows": 1}));
    assert_eq!(rows[0]["row"], 2);
    assert_eq!(rows[0]["heights"][3], 777);
    assert_eq!(rows[0]["heights"][2], 0, "the rest is still void");
}

#[test]
fn a_bad_corner_fails_the_whole_write() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 8}));
    // The good one first, so a server writing as it goes would commit
    // it before reaching the bad one. It must not.
    let reply = s.call(
        "set_heights",
        serde_json::json!({"corners": [
            {"row": 2, "k": 3, "height": 111},
            {"row": 9999, "k": 0, "height": 222}
        ]}),
    );
    let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
    assert!(failed, "expected a refusal, got {reply}");

    let rows = s.call_ok("get_heights", serde_json::json!({"from_row": 2, "rows": 1}));
    assert_eq!(rows[0]["heights"][3], 0, "the good write must not stick");
}

#[test]
fn a_cell_outside_the_narrowed_row_is_refused() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 8}));
    // An even row holds 22 cells, an odd row 21.
    s.call_ok("cell_at", serde_json::json!({"row": 0, "col": 21}));
    let reply = s.call("cell_at", serde_json::json!({"row": 1, "col": 21}));
    let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
    assert!(failed, "expected a refusal, got {reply}");
}

#[test]
fn the_second_round_of_tools_register_too() {
    let mut s = Server::start();
    let tools = s.list_tools();
    for want in ["render", "fill_cells", "undo"] {
        assert!(
            tools.contains(&want.to_string()),
            "{want} missing: {tools:?}"
        );
    }
}

#[test]
fn fill_cells_does_the_stagger_arithmetic_for_you() {
    // The hand-written version of this took 28 corners spelled out
    // from the stagger rule, which is what the primitive removes.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 12}));
    let out = s.call_ok(
        "fill_cells",
        serde_json::json!({
            "from_row": 4, "from_col": 8, "rows": 4, "cols": 4, "height": 16384
        }),
    );
    assert_eq!(out["filled_cells"], 16);
    assert_eq!(out["solid_cells"], 16, "exactly the cells asked for");
    assert_eq!(
        out["edge_cells"].as_u64().unwrap(),
        0,
        "and no rim: a cell owns its four words, so filling one does \
         not reach its neighbors"
    );
    assert_eq!(
        out["solid_cells"].as_u64().unwrap()
            + out["edge_cells"].as_u64().unwrap()
            + out["void_cells"].as_u64().unwrap(),
        out["cells"].as_u64().unwrap(),
        "every cell is exactly one kind"
    );
}

#[test]
fn render_shows_the_shape_with_the_stagger_resolved() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 12}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({
            "from_row": 4, "from_col": 8, "rows": 4, "cols": 4, "height": 16384
        }),
    );

    let reply = s.call("render", serde_json::json!({}));
    let map = reply["result"]["content"][0]["text"].as_str().unwrap();
    assert!(map.contains("16384"), "the legend names the height:\n{map}");
    assert!(map.contains("16 solid"), "{map}");
    assert!(map.contains(':'), "the rim shows:\n{map}");
    // An odd row is indented one character; without that the map is a
    // lie, since a column of characters would not be a column of cells.
    let lines: Vec<&str> = map.lines().collect();
    let row5 = lines.iter().find(|l| l.starts_with("   5 ")).unwrap();
    assert_eq!(&row5[5..6], " ", "an odd row is indented:\n{map}");
}

#[test]
fn undo_steps_back_and_refuses_when_there_is_nothing_to_step_back_to() {
    let mut s = Server::start();
    let fresh = s.call_ok("new_level", serde_json::json!({"rows": 12}));
    assert_eq!(fresh["solid_cells"], 0);

    s.call_ok(
        "fill_cells",
        serde_json::json!({
            "from_row": 4, "from_col": 8, "rows": 4, "cols": 4, "height": 16384
        }),
    );
    let back = s.call_ok("undo", serde_json::json!({}));
    assert_eq!(back["solid_cells"], 0, "the fill is gone");
    assert_eq!(back["edge_cells"], 0);

    // One more undo reaches the level new_level replaced; the one
    // after that has nowhere to go and must say so rather than
    // quietly doing nothing.
    s.call_ok("undo", serde_json::json!({}));
    let reply = s.call("undo", serde_json::json!({}));
    let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
    assert!(failed, "expected a refusal, got {reply}");
}

#[test]
fn a_level_survives_save_and_load_through_a_file() {
    let dir = std::env::temp_dir().join(format!("level-editor-test-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let path = dir.join("round-trip.level");
    let path_s = path.to_str().unwrap().to_string();

    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 14}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({
            "from_row": 2, "from_col": 4, "rows": 4, "cols": 5, "height": 16384
        }),
    );
    let before = s.call_ok("lattice_info", serde_json::json!({}));

    let saved = s.call_ok("save", serde_json::json!({"path": path_s}));
    assert!(saved["bytes"].as_u64().unwrap() > 0);

    // A fresh level, then load it back over the top.
    s.call_ok("new_level", serde_json::json!({"rows": 4}));
    let after = s.call_ok("load", serde_json::json!({"path": path_s}));
    assert_eq!(after["rows"], before["rows"]);
    assert_eq!(after["solid_cells"], before["solid_cells"]);
    assert_eq!(after["edge_cells"], before["edge_cells"]);
    assert_eq!(after["void_cells"], before["void_cells"]);

    // The file is text a human can read, one line per cell row.
    let text = std::fs::read_to_string(&path).unwrap();
    // THE CONSTANT, not the number. Spelled out, this assertion fails
    // on the version bump that is the one thing about it that is
    // supposed to change, and says nothing about the grammar.
    let magic = format!(
        "sisyphus-level {}",
        level_editor_core::format::FORMAT_VERSION
    );
    assert!(text.contains(&magic), "{text}");
    assert!(text.contains("rows 14"));
    assert!(text.lines().any(|l| l.starts_with("2 ")), "a cells row");

    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn loading_a_file_it_cannot_account_for_is_refused() {
    let dir = std::env::temp_dir().join(format!("level-editor-bad-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let path = dir.join("not-a-level");
    std::fs::write(&path, "hello\n").unwrap();
    let path_s = path.to_str().unwrap().to_string();

    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 6}));
    let reply = s.call("load", serde_json::json!({"path": path_s}));
    let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
    assert!(failed, "expected a refusal, got {reply}");

    // And the level under edit is untouched by the failed load.
    let info = s.call_ok("lattice_info", serde_json::json!({}));
    assert_eq!(info["rows"], 6);

    std::fs::remove_dir_all(&dir).ok();
}

#[test]
fn render_image_returns_a_png() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 14}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({
            "from_row": 2, "from_col": 4, "rows": 6, "cols": 8, "height": 16384
        }),
    );

    let reply = s.call(
        "render_image",
        serde_json::json!({"width": 96, "height": 72}),
    );
    assert!(reply.get("error").is_none(), "{reply}");
    let block = &reply["result"]["content"][0];
    assert_eq!(block["type"], "image");
    assert_eq!(block["mimeType"], "image/png");

    // The protocol carries it base64; check it decodes to a real PNG
    // rather than trusting the label.
    let b64 = block["data"].as_str().expect("image data");
    let bytes = decode_b64(b64);
    assert_eq!(&bytes[0..8], b"\x89PNG\r\n\x1a\n", "not a PNG");
    assert_eq!(&bytes[16..20], &96u32.to_be_bytes());
    assert_eq!(&bytes[20..24], &72u32.to_be_bytes());
}

#[test]
fn an_unreasonable_render_size_is_refused() {
    // The cost is per pixel, so a careless request would otherwise
    // park the server for minutes.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 4}));
    for size in [
        serde_json::json!({"width": 0}),
        serde_json::json!({"height": 9000}),
    ] {
        let reply = s.call("render_image", size.clone());
        let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
        assert!(failed, "expected a refusal for {size}, got {reply}");
    }
}

/// Standard base64, decoded without taking a dependency for one test.
fn decode_b64(text: &str) -> Vec<u8> {
    const SET: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = Vec::new();
    let mut acc: u32 = 0;
    let mut bits = 0;
    for ch in text
        .bytes()
        .filter(|c| !c.is_ascii_whitespace() && *c != b'=')
    {
        let v = SET.iter().position(|c| *c == ch).expect("base64 alphabet") as u32;
        acc = (acc << 6) | v;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((acc >> bits) as u8);
        }
    }
    out
}

#[test]
fn connect_fits_a_run_and_reports_what_it_made() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 30}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 3, "rows": 5, "cols": 6, "height": 16384}),
    );
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 22, "from_col": 3, "rows": 5, "cols": 6, "height": 16404}),
    );

    let made = s.call_ok(
        "connect",
        serde_json::json!({
            "from_row": 4, "from_col": 5, "to_row": 24, "to_col": 5, "width": 3
        }),
    );
    assert_eq!(made["from_height"], 16384);
    assert_eq!(made["to_height"], 16404);
    assert_eq!(made["width"], 3);
    assert!(made["grade"].as_f64().unwrap() > 0.0);

    // The gap is ground now, so the level grew solid cells.
    assert!(made["solid_cells"].as_u64().unwrap() > 60);
}

#[test]
fn a_run_that_will_not_fit_says_why_and_by_how_much() {
    // Refusing beats drawing a cliff, and the numbers are the useful
    // part: they say how much further apart the endpoints must be.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 16}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 2, "rows": 3, "cols": 4, "height": 16384}),
    );
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 8, "from_col": 2, "rows": 3, "cols": 4, "height": 16584}),
    );

    let reply = s.call(
        "connect",
        serde_json::json!({"from_row": 3, "from_col": 3, "to_row": 9, "to_col": 3}),
    );
    let text = format!("{reply}");
    assert!(
        text.contains("per cell"),
        "no numbers in the refusal: {text}"
    );

    // A diagonal is refused too, and says what to do about it.
    let reply = s.call(
        "connect",
        serde_json::json!({"from_row": 3, "from_col": 3, "to_row": 9, "to_col": 4}),
    );
    assert!(format!("{reply}").contains("neither a row"), "{reply}");
}

#[test]
fn ramp_and_steps_and_rim_reach_the_level() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 24}));

    let out = s.call_ok(
        "ramp",
        serde_json::json!({
            "from_row": 2, "from_col": 4, "rows": 12, "cols": 6,
            "start": 16384, "end": 16544, "axis": "row"
        }),
    );
    assert!(out["corners_written"].as_u64().unwrap() > 0);
    assert!(out["solid_cells"].as_u64().unwrap() > 0);

    // Treads turn the same call into terraces.
    let out = s.call_ok(
        "ramp",
        serde_json::json!({
            "from_row": 2, "from_col": 12, "rows": 12, "cols": 6,
            "start": 16384, "end": 16544, "axis": "row", "treads": 4
        }),
    );
    assert!(out["corners_written"].as_u64().unwrap() > 0);

    let out = s.call_ok(
        "rim",
        serde_json::json!({
            "from_row": 2, "from_col": 4, "rows": 12, "cols": 6, "delta": 40
        }),
    );
    assert!(out["corners_written"].as_u64().unwrap() > 0);
}

#[test]
fn an_unknown_axis_is_refused_by_name() {
    // A run laid along the wrong axis looks like a bug in the
    // lattice, so a typo must not quietly pick one.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 12}));
    let reply = s.call(
        "ramp",
        serde_json::json!({
            "from_row": 2, "from_col": 2, "rows": 4, "cols": 4,
            "start": 16384, "end": 16440, "axis": "diagonal"
        }),
    );
    let failed = reply.get("error").is_some() || reply["result"]["isError"] == true;
    assert!(failed, "expected a refusal, got {reply}");
}

#[test]
fn ring_frames_a_rectangle_and_mirror_is_idempotent() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 28}));

    let out = s.call_ok(
        "ring",
        serde_json::json!({
            "from_row": 2, "from_col": 2, "rows": 20, "cols": 16,
            "thickness": 2, "height": 16384
        }),
    );
    assert!(out["corners_written"].as_u64().unwrap() > 0);
    // The band is ground and the middle is not.
    let band = s.call_ok("cell_at", serde_json::json!({"row": 2, "col": 2}));
    assert_eq!(band["occupied"], true);
    let middle = s.call_ok("cell_at", serde_json::json!({"row": 11, "col": 9}));
    assert_eq!(middle["occupied"], false, "a ring filled its middle");

    // Something asymmetric on the left, then mirror.
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 6, "from_col": 3, "rows": 4, "cols": 2, "height": 16560}),
    );
    let region = serde_json::json!({
        "from_row": 2, "from_col": 2, "rows": 20, "cols": 16
    });
    s.call_ok("mirror", region.clone());

    // RUNNING IT TWICE MUST CHANGE NOTHING. A full reflection is not
    // reversible here, since the mirror line snaps to the lattice;
    // copying left onto right leaves the source alone, so it is.
    let before = s.call_ok("lattice_info", serde_json::json!({}));
    s.call_ok("mirror", region);
    let after = s.call_ok("lattice_info", serde_json::json!({}));
    assert_eq!(before["solid_cells"], after["solid_cells"]);
    assert_eq!(before["edge_cells"], after["edge_cells"]);
    assert_eq!(before["void_cells"], after["void_cells"]);
}

#[test]
fn set_cells_writes_a_wall_that_set_heights_cannot() {
    // The tool that matches the ROM's storage. Two neighboring cells
    // hold their own height for the edge between them, so the edge is
    // a wall; set_heights keeps the copies in step and would level it.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 12}));
    s.call_ok(
        "set_cells",
        serde_json::json!({"cells": [
            {"row": 4, "col": 8, "heights": [16384, 16384, 16384, 16384]},
            {"row": 4, "col": 9, "heights": [16340, 16340, 16340, 16340]}
        ]}),
    );

    let west = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 8}));
    let east = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 9}));
    // +$2 is east on the west cell, +$6 is west on the east cell, and
    // they name the same corner.
    assert_eq!(west["heights"][1], 16384);
    assert_eq!(east["heights"][3], 16340);

    // set_heights over that corner levels it, which is the difference.
    let k = east["corners"][3]["k"].as_i64().unwrap();
    let row = east["corners"][3]["row"].as_i64().unwrap();
    s.call_ok(
        "set_heights",
        serde_json::json!({"corners": [{"row": row, "k": k, "height": 16300}]}),
    );
    let west = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 8}));
    let east = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 9}));
    assert_eq!(west["heights"][1], 16300);
    assert_eq!(east["heights"][3], 16300);
}

#[test]
fn set_cells_refuses_the_whole_call_for_one_bad_cell() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 12}));
    let bad = s.call(
        "set_cells",
        serde_json::json!({"cells": [
            {"row": 4, "col": 8, "heights": [16384, 16384, 16384, 16384]},
            {"row": 1, "col": 21, "heights": [16384, 16384, 16384, 16384]}
        ]}),
    );
    assert!(bad.get("error").is_some(), "a narrowed odd row: {bad}");

    // And the good cell in the same call was not written.
    let cell = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 8}));
    assert_eq!(cell["heights"][0], 0);
}

#[test]
fn a_rail_walks_the_headings_it_is_given() {
    // THE STAIRCASE IS THE WHOLE REASON THIS TOOL EXISTS. A southeast
    // run advances its column every OTHER row, so walking it by adding
    // to the row and the column lands somewhere else and draws a rail
    // nobody asked for. These landings are what that mistake changes.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 32}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 1, "rows": 26, "cols": 18, "height": 16384}),
    );
    let out = s.call_ok(
        "draw_rail",
        serde_json::json!({
            "row": 6, "col": 4,
            "legs": [
                {"heading": "southeast", "cells": 4},
                {"heading": "southwest", "cells": 4},
            ],
        }),
    );
    let anchors = out["rails"][0]["anchors"].as_array().expect("anchors");
    assert_eq!(anchors.len(), 3, "a two leg run has three anchors");
    let at = |i: usize| (anchors[i]["row"].as_i64(), anchors[i]["col"].as_i64());
    assert_eq!(at(0), (Some(6), Some(4)));
    assert_eq!(
        at(1),
        (Some(10), Some(6)),
        "southeast four from row 6 col 4"
    );
    assert_eq!(at(2), (Some(14), Some(4)), "southwest four from there");

    // THE HEIGHT COMES BACK, and it is the terrain's rather than the
    // caller's, because the caller never gave one.
    for a in anchors {
        assert!(
            a["height"].as_i64().expect("a height") > 16384,
            "an anchor on ground of 16384 reported {}",
            a["height"]
        );
    }

    // A misspelled heading is refused, not read as north.
    let bad = s.call(
        "draw_rail",
        serde_json::json!({"row": 6, "col": 4, "legs": [{"heading": "south", "cells": 2}]}),
    );
    assert!(
        bad.to_string().contains("not a heading"),
        "a bad heading went through: {bad}"
    );
}

#[test]
fn rails_are_added_cleared_and_undone_without_touching_the_field() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 32}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 1, "rows": 26, "cols": 18, "height": 16384}),
    );
    let before = s.call_ok("lattice_info", serde_json::json!({}));

    s.call_ok(
        "add_rail",
        serde_json::json!({"anchors": [{"row": 6, "col": 4}, {"row": 10, "col": 6}]}),
    );
    let two = s.call_ok(
        "add_rail",
        serde_json::json!({"anchors": [{"row": 14, "col": 4}, {"row": 18, "col": 6}]}),
    );
    assert_eq!(two["rails"].as_array().expect("rails").len(), 2);

    // THE FIELD IS UNTOUCHED. A rail is drawn over the terrain and
    // never written into it, and the cell counts are what would move
    // if it were. Not the whole report: laying a rail IS an edit, so
    // undo_depth is meant to change and comparing it would just make
    // this fail for the one reason it does not care about.
    let after = s.call_ok("lattice_info", serde_json::json!({}));
    for key in ["solid_cells", "edge_cells", "void_cells", "corners"] {
        assert_eq!(
            after[key], before[key],
            "laying a rail changed {key} in the height field"
        );
    }
    assert!(
        after["undo_depth"].as_i64() > before["undo_depth"].as_i64(),
        "laying a rail did not record anything to undo"
    );

    let cleared = s.call_ok("clear_rails", serde_json::json!({}));
    assert_eq!(cleared["removed"].as_i64(), Some(2));
    assert!(cleared["rails"].as_array().expect("rails").is_empty());

    // Undo puts them back, so a fence can be tried and taken out.
    s.call_ok("undo", serde_json::json!({}));
    let back = s.call_ok(
        "add_rail",
        serde_json::json!({"anchors": [{"row": 20, "col": 4}, {"row": 24, "col": 6}]}),
    );
    assert_eq!(
        back["rails"].as_array().expect("rails").len(),
        3,
        "undo did not bring the cleared rails back"
    );
}

#[test]
fn a_rail_over_void_is_refused_with_the_cell_that_is_wrong() {
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 32}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 1, "rows": 8, "cols": 18, "height": 16384}),
    );
    // Row 20 is inside the lattice and outside the platform, so this
    // is the void check rather than the lattice one.
    let bad = s.call(
        "add_rail",
        serde_json::json!({"anchors": [{"row": 4, "col": 4}, {"row": 20, "col": 4}]}),
    );
    let text = bad.to_string();
    assert!(text.contains("void"), "unhelpful refusal: {text}");
    assert!(
        text.contains("20"),
        "the refusal does not name the cell: {text}"
    );
}

#[test]
fn posts_stand_a_runs_ends_on_the_ground() {
    // A POST AT EACH FREE END, which is what the arcade's fences have
    // and what makes a rail read as fastened down. Two anchors more
    // than the walk itself, both on the cells the run already ends on,
    // both at the ground rather than over it.
    let mut s = Server::start();
    s.call_ok("new_level", serde_json::json!({"rows": 32}));
    s.call_ok(
        "fill_cells",
        serde_json::json!({"from_row": 2, "from_col": 1, "rows": 26, "cols": 18, "height": 16384}),
    );
    let run = serde_json::json!({
        "row": 6, "col": 4,
        "legs": [{"heading": "southeast", "cells": 4}],
    });

    let bare = s.call_ok("draw_rail", run.clone());
    assert_eq!(
        bare["rails"][0]["anchors"]
            .as_array()
            .expect("anchors")
            .len(),
        2,
        "posts are off unless asked for"
    );
    s.call_ok("clear_rails", serde_json::json!({}));

    let mut posted = run;
    posted["posts"] = serde_json::json!(true);
    let out = s.call_ok("draw_rail", posted);
    let anchors = out["rails"][0]["anchors"].as_array().expect("anchors");
    assert_eq!(
        anchors.len(),
        4,
        "a one leg run with posts has four anchors"
    );

    let at = |i: usize| (anchors[i]["row"].as_i64(), anchors[i]["col"].as_i64());
    assert_eq!(at(0), at(1), "the first post is not under the run's start");
    assert_eq!(at(2), at(3), "the last post is not under the run's end");
    assert_eq!(
        at(1),
        (Some(6), Some(4)),
        "the run no longer starts where it was asked to"
    );

    // THE FEET ARE LOWER, and by the same amount at both ends. A post
    // of no length is the failure this catches: the file would carry
    // two extra anchors and the render would show nothing.
    let foot = |i: usize| anchors[i]["foot"].as_bool().expect("a foot flag");
    let height = |i: usize| anchors[i]["height"].as_i64().expect("a height");
    assert_eq!(
        [foot(0), foot(1), foot(2), foot(3)],
        [true, false, false, true],
        "the posts are not the two ends"
    );
    assert!(
        height(0) < height(1) && height(3) < height(2),
        "a foot came back at {} and {} against {} and {} for the rail over them",
        height(0),
        height(3),
        height(1),
        height(2)
    );
    assert_eq!(
        height(1) - height(0),
        height(2) - height(3),
        "the two posts are different lengths on flat ground"
    );
}
