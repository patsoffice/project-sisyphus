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
fn the_five_tools_register() {
    let mut s = Server::start();
    let mut tools = s.list_tools();
    tools.sort();
    assert_eq!(
        tools,
        vec![
            "cell_at".to_string(),
            "get_heights".to_string(),
            "lattice_info".to_string(),
            "new_level".to_string(),
            "set_heights".to_string(),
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
    assert_eq!(info["occupied_cells"], 0);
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
    // The east corner of (4,5) is the west corner of (4,6).
    let east = &cell["corners"][3];
    assert_eq!(east["word"], "+$6 east");

    s.call_ok(
        "set_heights",
        serde_json::json!({"corners": [
            {"row": east["row"], "k": east["k"], "height": 300}
        ]}),
    );

    let again = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 5}));
    assert_eq!(again["heights"][3], 300);
    assert_eq!(again["occupied"], true);
    let neighbor = s.call_ok("cell_at", serde_json::json!({"row": 4, "col": 6}));
    assert_eq!(neighbor["heights"][1], 300, "the shared corner is its west");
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
