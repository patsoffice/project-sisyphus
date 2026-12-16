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

| session | span | reached |
|---|---|---|
| attract | - | 163 |
| diagnostic modes | 7450f | 53 |
| two-player game | 2369f | 155 |
| recorded game (`tests/phosphor/movies/`) | - | 177 |
| high-score and death | 13435f | +2 uniquely |
| **union** | | **185** |
| **reached by nothing** | | **36** |

ATTRACT IS A STRICT SUBSET of the game sessions: it uniquely
contributes zero. The diagnostic movie uniquely adds four ($1A236,
$1A286, $1A41E, $028468), the two-player one adds a single routine
($017934), the recorded game five ($011B18, $014DEC, $016A20, $016E8E,
$025C74) and the high-score run TWO - $01216A from frame 12652 and
$01CD00 from frame 2366.

THE HIGH-SCORE ROW WAS COUNTED TWICE, BADLY, AND BOTH TIMES ARE WORTH
KEEPING. The first recording was taken against OUR build and spans
11741 frames; re-recorded against the Atari ROMs it spans 13435, and
the frames above are the second one's. The dark set was published as 38
before either was folded in, which is how $1216A and $1CD00 came to sit
on a list of routines nothing reaches while a tracked session reached
both. A census is only as current as the last movie added to it.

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

THE DIAGNOSTIC MODES ARE MOSTLY A BIOS EXERCISE. 54 of the 119
motherboard routines run inside that movie against 53 cartridge ones,
and only 6 of the 54 are modelled in src/bios.c. That is not port debt:
the BIOS is explicitly outside the cartridge count - see the head of
src/bios.h - and what the census buys there is a map of which BIOS the
self-test touches, in screen-sized clusters ($5236-$5584 at frames
1614-1616, $3A08/$3A54/$3A6A/$5388 at 2680-2682, $32BA/$33F4/$1E3E at
5128).

## The 36 nothing reaches

Every one is already ported, so this is a WITNESS problem rather than a
porting one. They cluster:

    $19xxx, 13 routines - the kind-3 sight and spawner-sight work:
      $1937C $193D8 $19460 $194BA $1953E $1960E $19692 $1973C
      $198BC $19976 $199D6 $19A40 $19E42
    $17xxx, 4 - $172C2 $1730C $176D2 $1778E
    $18xxx, 5 - $186AC $18972 $18A88 $18FFA $190EE
    $1D0xx-$1D2xx, 3 - $1D06A $1D1EC $1D242
    $28xxx, 4 - $2822E $28D02 $28E00 $28FDE
    and $11AC2 $1286E $12D46 $13D38 $15FE6 $1BB28 $2648C $26CFA

$1216A and $1CD00 were on this list until the high-score session was
folded in; $1216A is substituted now and $1CD00 is reached.

SPAWNING IS NOT THE MISSING INGREDIENT, which is the useful negative
result here. Enemies do spawn in attract - $18E6C, sis_spawnrec, enters
16 times from frame 374, carried as a control in the same run - and the
$19xxx block still never runs, over 20000 frames of it. So those
routines want a particular enemy KIND or a chase that player proximity
triggers, not merely something on the screen. $1D06A is the same shape
from the other side: it runs only when a slot's +$1F is 6, which
nothing on hand produces.

A session that makes the chasing enemies behave is worth more than any
other recording: a third of the dark set is behind it.

## Related

- `tests/phosphor/census.rhai` - the attract census candidates.py drives
- `tests/phosphor/movie_census.rhai` - this one, movie or attract
- `tools/movie_census.py` - builds the address list, crosses the result
  against the substituted rows and the ported set
- AGENTS.md, "Substituting a routine", for what to do with a candidate
  once its window is known
