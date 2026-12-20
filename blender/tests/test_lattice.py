"""Checks for the authoring lattice, with no Blender in the loop.

The geometry in sisyphus_level/lattice.py is derived from `paint_cell`
in src/terrain.c rather than guessed, so these assert the derivation
against what the painter does: the row widths it narrows, the cell
count it walks, and above all that neighboring cells AGREE about the
corner between them. That last one is the property overlapping strips
depend on, and it is the one a wrong stagger would break.

Teeth-tested: forcing the stagger to zero fails "south is the next
row's west" and nothing else, so the sharing checks are load bearing
rather than decorative.
"""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

from sisyphus_level import lattice  # noqa: E402

# Level 1's own height, the header's +$18. docs/level-format.md.
LEVEL1_ROWS = 0xA0

# 160 rows alternating 22 and 21.
LEVEL1_CELLS = 3440

# A cell is shared by four corners and a corner by at most four cells.
CELL_CORNERS = 4

EPSILON = 1e-9

failures = []


def check(name, got, want):
    if got != want:
        failures.append(f"{name}: got {got!r}, want {want!r}")


def check_true(name, cond):
    if not cond:
        failures.append(name)


def check_counts(p):
    """The painter's range test, and the count it implies."""
    check("row 0 width", lattice.row_width(p, 0), lattice.COLUMNS)
    check("row 1 width", lattice.row_width(p, 1), lattice.COLUMNS - 1)
    check("level 1 cells", lattice.cell_count(p), LEVEL1_CELLS)
    check("cells listed", len(lattice.cells(p)), LEVEL1_CELLS)

    # Every cell's corners must exist, or the mesh would reference a
    # vertex that was never built.
    index = lattice.corner_index(p)
    missing = [
        (rc, c)
        for rc in lattice.cells(p)
        for c in lattice.cell_corners(*rc)
        if c not in index
    ]
    check("every cell corner exists", missing[:3], [])

    # THE CONVERSE, and it is the half that was missing. Every generated
    # corner must also be USED. A width formula that over-generated left
    # two corners no cell referenced; Blender called them loose vertices
    # and an exporter would have written them as phantom heights.
    used = set()
    for row, col in lattice.cells(p):
        used.update(lattice.cell_corners(row, col))
    check("no corner goes unused", sorted(set(index) - used)[:3], [])
    return index


def check_sharing(p):
    """Neighbors must agree about the corner between them, both ways.

    A wrong stagger passes every count check and fails here, which is
    why these are the checks that matter.
    """
    east_west = []
    north_south = []
    side = []
    for row, col in lattice.cells(p):
        here = lattice.cell_corners(row, col)
        if col + 1 < lattice.row_width(p, row):
            east = lattice.cell_corners(row, col + 1)
            if here[lattice.WORD_EAST] != east[lattice.WORD_WEST]:
                east_west.append((row, col))
        if row + 2 < p.rows and col < lattice.row_width(p, row + 2):
            below = lattice.cell_corners(row + 2, col)
            if here[lattice.WORD_SOUTH] != below[lattice.WORD_NORTH]:
                north_south.append((row, col))
        # The corner on the row BETWEEN two such cells: a south corner
        # is also the west corner of a cell on the next row.
        nxt_col = col + row % 2
        if row + 1 < p.rows and nxt_col < lattice.row_width(p, row + 1):
            nxt = lattice.cell_corners(row + 1, nxt_col)
            if nxt[lattice.WORD_WEST] != here[lattice.WORD_SOUTH]:
                side.append((row, col))
    check("east agrees with west", east_west[:3], [])
    check("south agrees with north", north_south[:3], [])
    check("south is the next row's west", side[:3], [])

    # A corner serves at most four cells. One that collapsed into
    # another would serve more.
    users = {}
    for row, col in lattice.cells(p):
        for c in lattice.cell_corners(row, col):
            users[c] = users.get(c, 0) + 1
    check("no corner serves five cells", max(users.values()), CELL_CORNERS)


def check_geometry(p):
    """World space: a cell is a unit SQUARE, not a pre-projected diamond.

    The diamonds are the camera's job. A sheared, pre-projected grid
    draws correctly from straight above and carries the wrong face
    normals, so anything lighting it lights a shape the game does not
    have.
    """
    for row, col in ((0, 0), (1, 0), (7, 3), (40, 21)):
        pts = [
            lattice.corner_position(p, *c)[:2] for c in lattice.cell_corners(row, col)
        ]
        xs = sorted({round(x, 6) for x, _y in pts})
        ys = sorted({round(y, 6) for _x, y in pts})
        check(f"cell ({row},{col}) spans two x", len(xs), 2)
        check(f"cell ({row},{col}) spans two y", len(ys), 2)
        check_true(
            f"cell ({row},{col}) is square",
            abs((xs[1] - xs[0]) - p.cell_size) < EPSILON
            and abs((ys[1] - ys[0]) - p.cell_size) < EPSILON,
        )

    # THE SHARED CORNER MUST AGREE ON ITS POSITION whichever cell names
    # it. corner_position is defined through the cell a corner is the
    # WEST corner of, so the north, south and east roles are the ones
    # that could disagree, and a wrong world mapping would show here
    # rather than in the index checks.
    disagree = []
    for row, col in lattice.cells(p):
        here = lattice.cell_corners(row, col)
        geom = {
            lattice.WORD_WEST: (0.5, -0.5),
            lattice.WORD_EAST: (-0.5, 0.5),
            lattice.WORD_NORTH: (-0.5, -0.5),
            lattice.WORD_SOUTH: (0.5, 0.5),
        }
        cx, cy = lattice.cell_world(row, col)
        for word, (dx, dy) in geom.items():
            want = ((cx + dx) * p.cell_size, (cy + dy) * p.cell_size)
            got = lattice.corner_position(p, *here[word])[:2]
            if abs(got[0] - want[0]) > EPSILON or abs(got[1] - want[1]) > EPSILON:
                disagree.append((row, col, word))
    check("every corner role agrees on its position", disagree[:3], [])

    # Rows walk the world diagonal (1, 1) and columns walk (-1, 1),
    # which is what an isometric camera turns into screen down and
    # screen right. Two rows on, because one row moves half a step on
    # each axis in turn.
    here = lattice.cell_world(10, 4)
    down = lattice.cell_world(12, 4)
    right = lattice.cell_world(10, 5)
    check("two rows step (1, 1)", (down[0] - here[0], down[1] - here[1]), (1, 1))
    check("a column steps (-1, 1)", (right[0] - here[0], right[1] - here[1]), (-1, 1))

    # Height is scaling only and must not round away a step.
    a = lattice.corner_position(p, 0, 0, height=1)[2]
    b = lattice.corner_position(p, 0, 0, height=2)[2]
    check_true("one height step is visible", b - a > 0.0)


def main():
    p = lattice.LatticeParams(rows=LEVEL1_ROWS)
    index = check_counts(p)
    check_sharing(p)
    check_geometry(p)

    if failures:
        for f in failures:
            print(f"test_lattice: FAIL: {f}")
        return 1
    print(
        f"test_lattice ok: {LEVEL1_CELLS} cells, {len(index)} corners, sharing agrees"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
