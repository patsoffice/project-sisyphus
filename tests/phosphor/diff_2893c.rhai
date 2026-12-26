// diff_2893c.rhai - ROM-vs-C differential for $2893C, the switch
// fold, ported as sis_switch_sample. Stages the three bytes, plants
// the entry, and asserts the debounce rule and the edge latch against
// arithmetic on the sample the routine itself recorded. Throws on
// mismatch.
//
// Usage:
//   phosphor-script run tests/phosphor/diff_2893c.rhai \
//     --machine marblemadness <roms>
//
// THE SAMPLE CANNOT BE STAGED, AND DOES NOT NEED TO BE. $F60001 is
// I/O: a debugger write to it is ignored, so there is no way to hand
// this routine a chosen input. What makes the check work anyway is
// that the routine RECORDS what it read - $2895E stores the sample to
// the previous-sample byte - so reading that byte back after the call
// yields the exact input the other two rules were computed from. The
// expectations below are then arithmetic on a measured input rather
// than on a hoped-for one.
//
// WHAT VARIES, since the port does not. The sample reads $7F at the
// frame these vectors run, and $6F later in attract; either way it is
// the one input here a vector cannot move. That is still enough for
// both arms of the debounce, and the reason is bit 7: a bit the
// sample reads HIGH can only ever be set by the or, and a bit it
// reads LOW can only ever be cleared by the and, so a sample with at
// least one of each reaches both rules once prev and state vary over
// the spread below. A sample of $00 or $FF would leave one arm
// untested however many vectors ran, which is worth checking again if
// the frame count above ever changes.

import "mach" as h;

// OUR IMAGE AND NOT THE STOCK ONE: $2893C is substituted, so the stock
// set would check Atari against Atari.
let m = open_lenient("marblemadness", "build/romset-mod");

const PREV = 0x4003A8;
const STATE = 0x4003AA;
const EDGES = 0x4003AC;

// Enough frames that the port is being driven, few enough that the
// watchdog's budget is untouched by the plants below. budget() is
// deliberately not used: it resets, and a reset would undo this.
m.run_frames(8);
h::arm_trap(m);

let vectors = 0;

for prev in [0x00, 0xFF, 0x6F, 0x90, 0x5A, 0xA5, 0x0F, 0xF0] {
    for state in [0x00, 0xFF, 0x5A, 0xA5] {
      // TWO SEEDS FOR THE LATCH, AND THE SECOND ONE IS NOT DECORATION.
      // $28968 is `or.b D0,($4003AC).l`, so the routine ACCUMULATES
      // into this cell and never clears it. A row that always staged
      // zero cannot tell that from a plain store: the first version of
      // this file did exactly that, and `edges = ...` in place of
      // `edges |= ...` passed all 32 of its vectors. Seeding bit 0 -
      // a bit the sample never drops, so the fold never sets it -
      // makes the store lose it and the row fail.
      for seed in [0x00, 0x01] {
        h::poke8(m, PREV, prev);
        h::poke8(m, STATE, state);
        h::poke8(m, EDGES, seed);
        // The odd halves, which nothing in the fold may touch.
        h::poke8(m, PREV + 1, 0x3C);
        h::poke8(m, STATE + 1, 0x3C);
        h::poke8(m, EDGES + 1, 0x3C);

        h::plant(m, 0x401280, 0x2893C, "2893C", 5, []);

        let got_prev = h::rd8(m, PREV);
        let got_state = h::rd8(m, STATE);
        let got_edges = h::rd8(m, EDGES);

        // The sample, as the routine recorded it.
        let inp = got_prev;

        // A bit is SET when the last two samples both read it high and
        // CLEARED when both read it low: $28956 ors `prev & in` in and
        // $2895C ands `prev | in` over it.
        let want_state = (state | (prev & inp)) & (prev | inp);
        // And the latch takes the bits that WERE high and now are not,
        // ON TOP OF whatever it already held.
        let want_edges = seed | (state & (state ^ want_state));

        if got_state != want_state {
            throw "prev $" + prev.to_hex() + " state $" + state.to_hex() +
                " sample $" + inp.to_hex() + ": state is $" +
                got_state.to_hex() + " want $" + want_state.to_hex();
        }
        if got_edges != want_edges {
            throw "prev $" + prev.to_hex() + " state $" + state.to_hex() +
                " sample $" + inp.to_hex() + ": edges is $" +
                got_edges.to_hex() + " want $" + want_edges.to_hex();
        }
        for a in [PREV + 1, STATE + 1, EDGES + 1] {
            if h::rd8(m, a) != 0x3C {
                throw "the fold wrote $" + a.to_hex() +
                    ", an odd half no instruction in it touches";
            }
        }
        vectors += 1;
      }
    }
}

print("2893C ok: " + vectors + " vectors - the two-sample debounce, " +
      "the falling-edge latch accumulating over a seed, and the three " +
      "odd halves left alone");
