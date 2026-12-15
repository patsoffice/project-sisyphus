// probe_reach.rhai - when does each ported routine first run on the
// real board, if ever?
//
// A measuring tool, asserts nothing. It exists because reachability is
// the cheapest filter on a substitution candidate and the one that
// wastes the most time when skipped: a routine the attract loop never
// enters cannot be compared against the ROM however correct its port
// is, and the only way to find that out has been to probe one address
// at a time. $2648C is never reached in attract at all and $26B66 not
// until frame 1321, and both of those cost a session to learn.
//
// probe_attract.rhai asks the same question of six addresses chosen by
// hand. This asks it of every entry tools/callmap.py can name, which is
// every routine the port claims, and prints the frame of each one's
// first fire. The answer feeds two things directly: the `warmup` field
// in routines.rhai, and the order in which routines are worth
// substituting at all.
//
// THE BREAKPOINT SET SHRINKS, which is what makes this affordable. An
// address is dropped the moment it fires, so the common routines leave
// the set in the first few windows and the long tail is probed by a
// set small enough to run fast. The cost is therefore paid by the
// routines that never fire, which is the right way round.
//
// WHAT IT CANNOT SEE, and the reason the last section is a list rather
// than a verdict: "never fired" means never fired HERE - in attract,
// with no coin, inside the cap. A routine that only runs in a coined
// game, on a later level, or on a fault path is indistinguishable from
// dead code by this test. Those need the play phase below, and the
// ones that survive even that are a question, not a finding.
import "../../build/callmap" as cm;

// The ported set, as the ROM's own addresses. An alias - two entries
// answered by one port - is armed separately, because a call to the
// alias is a real fire and canonicalising it here would hide it.
let watch = [];
for row in cm::callmap() { watch.push(row[1]); }
for row in cm::aliases() {
    let dup = false;
    for a in watch { if a == row[0] { dup = true; } }
    if !dup { watch.push(row[0]); }
}
print("## " + watch.len() + " ported entries armed");

let todo = [];
for a in watch { todo.push(a); }
let fired = [];
let at = [];

// Run until nothing is left to find or the cap is reached, reporting
// each fire as it happens: the run is long enough that a silent one
// looks like a hang.
fn sweep(m, todo, fired, at, cap, window, label) {
    print("## " + label + ": cap frame " + cap);
    loop {
        if todo.len() == 0 { print("## all armed entries fired"); break; }
        if m.frame_count() > cap { break; }
        let ok = true;
        try { m.run_until(0, todo, window); } catch (err) { ok = false; }
        if !ok { continue; }
        let p = m.pc(0);
        let found = false;
        for a in todo { if a == p { found = true; } }
        if !found {
            print("## stopped at $" + p.to_hex() + " frame " + m.frame_count()
                  + " with no match - fault or watchdog");
            break;
        }
        fired.push(p);
        at.push(m.frame_count());
        print("FIRE $" + p.to_hex() + " frame " + m.frame_count()
              + "  (" + fired.len() + " seen, " + (todo.len() - 1) + " left)");
        let next = [];
        for a in todo { if a != p { next.push(a); } }
        todo.clear();
        for a in next { todo.push(a); }
    }
    [todo, fired, at]
}

let r = sweep(m, todo, fired, at, 2400, 60, "phase 1: attract, no coin");
todo = r[0]; fired = r[1]; at = r[2];
let after_attract = fired.len();

// PHASE 2 NEEDS A COIN, and most of the game is behind it: the round
// chain runs in attract but nothing that reads a control does. Two
// coins and a start, held for long enough to debounce - $28972's
// differential establishes that the debounced state is what the game
// reads, not the raw line.
print("## coining up at frame " + m.frame_count());
m.input("coin", true);
m.run_frames(10);
m.input("coin", false);
m.run_frames(10);
m.input("p1_start", true);
m.run_frames(10);
m.input("p1_start", false);
m.run_frames(30);

let r2 = sweep(m, todo, fired, at, m.frame_count() + 4000, 60,
               "phase 2: coined, playing");
todo = r2[0]; fired = r2[1]; at = r2[2];

print("## fired in attract: " + after_attract);
print("## fired only after the coin: " + (fired.len() - after_attract));
print("## never fired by frame " + m.frame_count() + ": " + todo.len());
let miss = "";
for a in todo { miss += " $" + a.to_hex(); }
print("##" + miss);

// The table, in fire order, for pasting into a handoff or a routine
// table. Frame is the FIRST fire, which is what `warmup` wants.
print("## first fire, in order:");
let i = 0;
while i < fired.len() {
    print("  $" + fired[i].to_hex() + "  frame " + at[i]);
    i += 1;
}
