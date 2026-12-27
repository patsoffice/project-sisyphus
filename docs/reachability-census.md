# Reachability census: what the game actually enters

A port that nothing executes can only ever be checked against host
fixtures, and a fixture written from the port agrees with the port's
bugs - that is how `sis_rcaba` kept a misread pointer cell until the
live game disagreed with it. So the question "can this routine be
reached at all?" decides whether a routine can ever be substituted, and
it is not answerable from the source.

`make candidates MAME_ROMS=<romdir>` answers it for ATTRACT, because
attract is what the substitution gates run in. `make census` answers it
for a RECORDED SESSION, which is how to tell a routine that the game
cannot reach from one that only the demo loop cannot reach.

    make census MAME_ROMS=~/ws/mame-runtime/roms \
        MOVIE=/tmp/some_movie FRAMES=7450
    make census MAME_ROMS=... BIOS=1          # the 119 BIOS routines
    make census MAME_ROMS=... ONLY=19E42,1D06A

Report-only, like `coverage`. It never fails a build.

## Two traps, both of which produced a confident wrong answer

**THE FRAME BOUND IS NOT A DETAIL.** A bound short of the movie's span
reports routines as never-entered that simply had not run yet. A
4000-frame census of the 7450-frame diagnostic movie reported NOTHING
entered, which reads exactly like a dead routine. Worse, a bound set
from a recollection rather than measured - 7200 against a real 7450 -
moved 38 routines that did run into a "tail after the inputs stop" that
did not exist, and the write-up of that run was wrong in both
directions.

Do not guess the span. `disasm replay --movie M --no-verify <roms>`
with no `--frames` prints it: `movie spans N`. `--no-verify` is needed
because a movie recorded on the stock set will not pass a CRC check
against a set carrying our ROM3 chips.

**A HOT ROUTINE EATS THE STOP BUDGET.** Every entry is a breakpoint
stop, and `$2893C` fires 1499 times in the diagnostic screens - enough
to exhaust the budget at frame 1544 and report 6 of 221 entered. The
census now retires an address after 40 hits and prints its count as
`>=40`. A reachability audit has no use for the 1500th hit, and
retiring it is what lets a rare routine deeper in the session be seen.

## WHICH MOVIES CAN DRIVE AN A/B ROW

A MENU CAN, A PLAYED GAME CANNOT, and "recorded" is not the
distinction. Replay is open-loop and our substituted routines cost
different cycles, so what matters is whether the session AMPLIFIES that
drift. A marble in motion does: a nudge landing a frame late becomes a
different trajectory and then a different decision. A menu does not -
it reads its controls, but its state machine is a cursor.

Measured, in this order, and the first conclusion was wrong:

- a $1216A row against a movie recorded on OUR build failed
  one-sidedly, the control reaching the routine 60 times and the
  substituted run never;
- re-recorded against the Atari ROMs so the control is faithful, the
  row failed exactly the same way;
- pointed at an EARLY routine instead - $1B5A6 at frame 939, already
  substituted, so no new code was in play - the two runs disagreed on
  their first paired call, the control passing $FFFEA748 and ours
  $FFFE598B. Different ARGUMENTS, not a different answer.
- from which "no movie can drive a row" looked settled. Then $28468
  under the DIAGNOSTIC movie agreed on all 60 calls, on a recording
  taken against our own build at that.

So `ab_sub` takes `movie: "diag"` for the menu recording and
`movie: true` for the game one, and `tests/phosphor/movies/` tracks
both. Expect a game row to need state pairing if it can be made to
work at all.

AND THE WARMUP IS PART OF THE TEST, not a detail to set loosely.
$28468's row at warmup 40 takes its sixty calls from frame 47, during
the boot: sis_effortpair reads zero throughout, the rotation and snap
are no-ops, and four of ten deliberate breaks are caught. At 3200 the
movie is navigating the menu instead and eight of ten are caught, the
whole rotation and snap at 60 of 60. Same movie, same routine, same
port - a window 3000 frames earlier simply had nothing in it. Pick the
warmup from where the session DOES the thing, not from where the
routine first fires.

## What the sessions on hand reach

Cartridge routines, out of the 221 at or above $10000:

| session | span | reached | uniquely |
|---|---|---|---|
| attract | - | 163 | 0 |
| diagnostic modes | 7450f | 127 | 4 |
| two-player game | 2369f | 155 | 0 |
| recorded game (`tests/phosphor/movies/`) | 2413f | 172 | 0 |
| player split | 1869f | 148 | 0 |
| **high-score, all six levels** | **13435f** | **205** | **31** |
| **union** | | **210** | |
| **reached by nothing** | | **11** | |

ONE SESSION CARRIES THIS. The high-score recording plays all six
levels, and that is the whole difference: it uniquely contributes 31
routines where every other game session contributes NONE. Attract,
two-player, the tracked game movie and the player-split run are all
subsets of it. Only the diagnostic movie adds anything of its own, and
only four.

THESE NUMBERS WERE WRONG TWICE AND THE REASON IS WORTH THE SPACE. An
earlier revision said 38, then 36 and 185, from two mistakes: the
high-score session was only ever queried for NAMED addresses and never
run over all 221, and the table was then patched BY HAND rather than
recomputed, so a list of "routines nothing reaches" ended up carrying
two that something reaches. Worse, the wide passes were silently
truncated - see the stop budget above - which is why the diagnostic
session read 53 here and reads 127 now. Derive the table from the
script over complete passes, or do not quote it.

WHAT THE DIAGNOSTIC MOVIE STILL OWNS is $1A236, $1A286, $1A41E and
$028468 - the last of which is substituted and gated from that
recording, since a menu replays the same on both builds. Everything
else any session has is also in the high-score run.

THE HIGH-SCORE MOVIE EXISTS TWICE and only the second is usable: the
first was recorded against OUR build and spans 11741 frames, the
re-recording is against the Atari ROMs and spans 13435. The frames
quoted anywhere in this file are the second one's.

A MOVIE THAT FINISHES THE GAME IS WORTH MORE THAN SEVERAL THAT DO NOT.
Four separate gameplay recordings - attract, two-player, the tracked
movie, a player split - contribute nothing between them that the
high-score run does not already have, because none of them leaves
level 1. The next recording worth making is whatever reaches a state
none of these do, not another game.

$1CD00 IS WORTH A NOTE because its gating is the opposite of rare. It
is the surface collision resolver - walk a plane group from $24C5E,
take two sample points of the object, and bounce, slide, or on a hard
enough impact play sound $46 and destroy it, which for a player slot is
death. Its ONLY caller is $29CCE, and $29CCE runs in every session:
attract from frame 378, two-player from 549, the recorded game from
179. So the collision driver is always running and only one session
ever dispatches into this resolver, because the eight call sites are
each behind a condition. Patrick identified the condition from the
gameplay: a marble going through a TUBE, which is a plane group of its
own, and the position written back from $400684/$400688/$40068C on
both the bounce and slide paths is the de-penetration that implies.

THE DIAGNOSTIC MODES ARE MOSTLY A BIOS EXERCISE. 89 of the 119
motherboard routines run inside that movie, against 127 cartridge ones,
and 13 of the 89 are among the 16 modelled in src/bios.c - every one of
those 16 bar three. That is not port debt: the BIOS is explicitly
outside the cartridge count, see the head of src/bios.h. What the
census buys there is a map of which BIOS the self-test touches, in
screen-sized clusters ($5236-$5584 at frames 1614-1616,
$3A08/$3A54/$3A6A/$5388 at 2680-2682, $32BA/$33F4/$1E3E at 5128).

    make census MAME_ROMS=... MOVIE=... FRAMES=... BIOS=1

## $400394 IS THE LEVEL, AND 13 OF THE DARK SET WANT LEVEL 4

The $19xxx cluster is not gated on enemies, which is worth knowing
before recording anything to chase it. Its root is $19BAA and the whole
body of that routine sits behind one test:

    if (_DAT_00400394 == 4) {
        if (DAT_00400762 != 0 && (_DAT_00400010 & 7) == 0)
            FUN_00019a40();          // the spawner-sight worker
        ... for each of ten records at $4019F8 + n*$38 whose +$18 is
            set ...
            FUN_00019e42(iVar7);     // the sight pack

$19BAA ITSELF RUNS EVERYWHERE - attract from frame 378, two-player
from 549, the recorded game and the player-split run both from 179,
40-plus hits each - and returns immediately every time. $400394 is the
LEVEL number, not an abstract state: diff_15884.rhai pokes it under
that name, and $16F6C tests it against 4 to pick its shifted row run.
Watched across 2600 frames of attract it takes only 0 and 1 - set to 0
at frame 3, 1 at 307, 0 at 312, 1 again at 1947.

AND THE HIGH-SCORE MOVIE GETS THERE, at frame 9183. All thirteen of
the $19xxx routines fire from that frame, $19A40 and $19E42 among them,
which is what a session that plays all six levels buys and no other
session on hand does. The level number is the condition; enemies are
not, and neither is anything about chasing.

## The 11 nothing reaches

Every one was already ported when this was written, so it read as a
WITNESS problem rather than a porting one. **That was the port now in
`old-ports/`.** Of the eleven, two are substituted here, `$15FE6` and
`$26CFA`, and the other nine are not, so for those it is both problems
at once. The list itself is unaffected: it says what the RECORDINGS
reach, which no change to our C can alter.

    $1286E $13D38 $15FE6 $176D2 $18A88
    $2648C $26CFA $2822E $28D02 $28E00 $28FDE

That is the whole list, over six sessions and 210 of 221 routines as
the inventory stood then. The
$19xxx sight block, $1D06A, $1D1EC, $1D242, $1CD00 and $1216A were all
on it before the high-score pass was run properly.

### $13D38 IS WITNESSED ANYWAY, BY ARMING

Being on this list is a statement about the RECORDINGS, not a verdict on
whether a routine can be compared, and $13D38 is where that distinction
was first cashed in. Its one call site is `case $0A` of the mode
dispatcher $253EC, and that mode is set only when the
marble touches a drive record of flavor `$0B` or `$0D` - the marble being
eaten. No session here loses a marble that way, so no window exists to
find, however long the scan.

Both board gates now reach it by POKING THE GATE and letting Atari's own
code arrive at the routine from there: two bytes on the player record at
$400018, the mode at +`$1A` and the countdown at +`$57`, after the
warmup and before the scan. `tests/phosphor/oracle_effects.rhai` gets 30
probes that way and `tests/phosphor/cycles_planted.rhai` gets its cost.

WHAT ARMING DOES AND DOES NOT BUY, because the rest of this list may be
tempted by it. The comparison is untouched: the snapshot is still taken
at Atari's own call with Atari's own arguments, and both runs still start
from that one snapshot. What is given up is the claim that the game gets
there, so an armed row proves only that IF it does, the port agrees. A
row must poke the smallest thing that opens the path and never a value
the routine reads back as input, and it must say in its own note which
bytes it armed. Removing the arming has to FAIL the row rather than
quieten it - that is checked for $13D38 and it reports "no probe ran".

AN ARMED WINDOW CLOSES, and that is the practical limit on the probe
count. $13D38's ends in a board reset, and the mechanism is worth
spelling out because "the watchdog fired" invites exactly the wrong
conclusion, that something stopped kicking it.

NOTHING STOPS KICKING IT. The pet is `clr.w $880000` at $28830, the LAST
statement of a nine-call chain in $28788, and the CPU never arrives: it
is stuck in the block copy at $13636 in $1344C, `move.w (A2)+,(A4)+`,
with A4 = `$003FED74` - BELOW the `$400000` RAM base. $13620 computes
that destination as `$40076E` plus twice a SIGN-EXTENDED word taken from
a script, so a script that is not this walk's yields a wild negative
index and the copy walks off into unmapped space, which neither faults
nor returns. Breakpoints on all nine chain entries go unhit while it is
stuck, which is what proves the CPU is inside the chain rather than
skipping past the pet.

The script is the DISPATCHER's doing: `case $0A`'s tail plants `$1D752`
or `$1D798` into the target drive record's +`$36` and calls $12896 on
it, on the strength of a collision that never happened. So **only the
ticks are safe to arm, never the completion**. The hang starts on the
tick the routine answers 1 and never before, which is measurable: at
countdowns `$04`, `$08`, `$14` and `$20` the last kick lands at frames
615, 624, 647 and 671, each exactly two frames per tick from the arming.
Arming the target's flavor to `$0D` as well does NOT fix it - tried,
same $13636 - so this state cannot be made consistent with a poke or
three, and a row has to stop short of the handoff instead.

THE PROBE COUNT NEEDS REAL MARGIN FOR THAT, because a probe is not a
tick: a call whose window crosses a frame is dropped and still advances
the timeline. $13D38's row asks for 24 of its 32 ticks for that reason.
A reset landing mid-scan would end the loop quietly - fewer probes,
still reported "ok" - which is silent coverage loss rather than a
failure.

THAT IS THE ARMING AND NOT THE PORT, and the way to establish which is a
CONTROL rather than an argument: the same pokes at the same frame on
`build/romset-stock`, where Atari's own routine runs and ours is never
reached, fire in the same frame 654 after the same last kick at 647,
through the same $026Cxx loop. Run that control before reading a reset
as a regression.

ENEMIES ARE NOT THE MISSING INGREDIENT, and the first reading of this
file said they were. Enemies do spawn in attract - $18E6C,
sis_spawnrec, enters 16 times from frame 374, carried as a control in
the same run - and the $19xxx block still never runs over 20000 frames
of it, from which "those routines want a particular enemy KIND or a
chase" looked like the answer. It is not: they want LEVEL 4, per the
section above. Patrick also notes there are no enemies at all on the
first level, which is why a 1869-frame two-player recording that never
left it reaches none of this.

$1D06A IS REACHED NOW TOO, which retires a long-standing note. The
comment above rom3_13334 says attract enters it zero times in 40 tries
from frame 360 and that its thirteen pen tables were checked against
$1D06A's own instructions because nothing ran it. The high-score
session runs it. Those tables can be witnessed against the game now
rather than against the listing.

## Related

- `tests/phosphor/census.rhai` - the attract census candidates.py drives
- `tests/phosphor/movie_census.rhai` - this one, movie or attract
- `tools/movie_census.py` - builds the address list, crosses the result
  against the substituted rows and the ported set
- AGENTS.md, "Substituting a routine", for what to do with a candidate
  once its window is known
