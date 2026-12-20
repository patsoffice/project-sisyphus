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
    """A cell is a 2:1 diamond, and odd rows stagger half a column."""
    north = lattice.corner_position(p, -1, 0)
    south = lattice.corner_position(p, 1, 0)
    west = lattice.corner_position(p, 0, 0)
    east = lattice.corner_position(p, 0, 1)
    width = east[0] - west[0]
    height = north[1] - south[1]
    check("cell width", round(width, 6), round(p.col_pitch, 6))
    check("cell is 2:1", round(height, 6), round(width / 2.0, 6))

    stagger = lattice.corner_position(p, 1, 0)[0] - lattice.corner_position(p, 0, 0)[0]
    check_true(
        "odd rows stagger half a column",
        abs(stagger - 0.5 * p.col_pitch) < EPSILON,
    )

    # THE WORD NAMES MUST INDEX THE RIGHT POINTS. cell_corners builds a
    # tuple in word order, so the correspondence is positional and a
    # reordering would survive the sharing checks if the constants moved
    # with it. Pin it against geometry instead.
    c = lattice.cell_corners(2, 5)
    y_north = lattice.corner_position(p, *c[lattice.WORD_NORTH])[1]
    y_south = lattice.corner_position(p, *c[lattice.WORD_SOUTH])[1]
    x_west = lattice.corner_position(p, *c[lattice.WORD_WEST])[0]
    x_east = lattice.corner_position(p, *c[lattice.WORD_EAST])[0]
    check_true("north is above south", y_north > y_south)
    check_true("west is left of east", x_west < x_east)

    # Height is display scaling only and must not round away a step.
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
