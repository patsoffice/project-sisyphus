"""The cell and corner lattice a Marble Madness level is authored on.

NO `bpy` IN THIS MODULE, on purpose. The geometry is the part that has
to be right, and keeping it importable under plain python3 is what lets
blender/tests/test_lattice.py check it without a Blender install. The
addon imports this; this imports nothing of Blender's.

Everything here is derived from `paint_cell` in src/terrain.c, which is
the routine that decides where a height lands:

    sum = x + y - origin
    r   = (skew - x) + (sum >> 1)
    if (r >= 0 && r < 22 - (sum & 1))
        at = cells + (r + sum * 22) * 8

So a row holds 22 cells, 21 on an odd row, and the cell is eight bytes
of four words. Which word a sample lands in is chosen by where the cell
sits in the painting strip, and the four cases spell out the geometry:

    x == col0 && y == row0   ->  +4 alone
    x == colN && y == rowN   ->  +0 alone
    x == colN && y == row0   ->  +2 alone
    x == col0 && y == rowN   ->  +6 alone

Reading those as (low, high) on each axis puts +4 and +0 on opposite
corners and +2 and +6 on the other two, which makes a cell a DIAMOND
with one word per point:

    +4 north, +6 east, +0 south, +2 west

CORNERS ARE SHARED, which is the whole reason overlapping strips build
a continuous surface: a strip writes only the corners it owns and its
neighbor writes the rest. So the authored height field lives on the
CORNERS, not the cells, and a corner is shared by up to four cells.

The sharing works out to, for the cell at (row, col):

    +0 south  ->  corner (row + 1, col + row % 2)
    +2 west   ->  corner (row,     col)
    +4 north  ->  corner (row - 1, col + row % 2)
    +6 east   ->  corner (row,     col + 1)

which is checked both ways in the tests: the cell to its east must
agree about the corner between them, and so must the cell two rows
down.

WORLD POSITIONS HERE ARE A DISPLAY CHOICE AND NOT A FACT. The format
stores an index and four heights; it says nothing about pixels. The
pitches below exist so the mesh looks isometric in Blender, and the
real pixel footprint of a cell is still unmeasured: see
project-sisyphus-hame. Nothing exported depends on them.
"""

from dataclasses import dataclass

# A row holds this many cells, one fewer on an odd row. src/terrain.c's
# `r < 22 - (sum & 1)`.
COLUMNS = 22

# The four words of a cell, in the order src/terrain.c writes them.
WORD_SOUTH = 0
WORD_WEST = 1
WORD_NORTH = 2
WORD_EAST = 3

# Face winding: north, east, south, west walks the diamond's rim.
FACE_ORDER = (WORD_NORTH, WORD_EAST, WORD_SOUTH, WORD_WEST)


@dataclass(frozen=True)
class LatticeParams:
    """The lattice's shape, and how it is drawn.

    READ THESE FROM THE LEVEL FILE rather than spelling them in the
    addon. `rows` is the header's +$18 and varies per level; `columns`
    comes from the painter's range test and would change only if the
    port's reading of it changed, which is exactly the churn this
    indirection is here to absorb.
    """

    rows: int
    columns: int = COLUMNS
    # A cell is a SQUARE of this size in world space. The diamonds come
    # from the camera, not from the lattice: see corner_position.
    cell_size: float = 1.0
    # How tall one height step stands, relative to cell_size. A GUESS,
    # and one of the things project-sisyphus-hame has to measure: the
    # ratio of a height unit to a cell's footprint is not established.
    height_scale: float = 0.125


def row_width(params, row):
    """Cells in `row`. 22, or 21 where the painter narrows an odd row."""
    return params.columns - (row % 2)


def cells(params):
    """Every (row, col) the painter can write, in storage order."""
    return [
        (row, col)
        for row in range(params.rows)
        for col in range(row_width(params, row))
    ]


def cell_count(params):
    """How many cells a level of this height has.

    The painter's own count, which is what makes it a check rather than
    a restatement: 160 rows alternate 22 and 21, so level 1 holds 3440.
    """
    return sum(row_width(params, row) for row in range(params.rows))


def corners(params):
    """Every corner some cell names, in a stable order the mesh indexes by.

    DERIVED FROM THE CELLS, not from a width formula, and that is a
    correction rather than a preference. The formula was
    `columns + 1 - (row % 2)`, which over-generated on the last row: for
    160 rows the final cell row is odd, 21 wide with a stagger of one,
    so its south corners occupy k 1 through 21 of the row below, while
    the formula produced 0 through 22. The two extra corners belonged to
    no cell. Blender reported them as loose vertices and an exporter
    would have written them as phantom heights.

    Corner rows overhang the cells by one at each end, since a cell's
    north corner sits on the row above and its south corner on the row
    below. Deriving gets that right without stating it twice: a corner
    exists exactly when a cell names it.

    Sorted, so the order is (row, k) and a vertex index is stable across
    runs. The mesh, the exporter and the validator all index by it.
    """
    seen = set()
    for row, col in cells(params):
        seen.update(cell_corners(row, col))
    return sorted(seen)


def corner_index(params):
    """A (row, k) -> vertex index map, matching `corners` order."""
    return {rk: i for i, rk in enumerate(corners(params))}


def cell_corners(row, col):
    """The four corners of a cell, in WORD order.

    Index 0 is word +$0 and index 3 is word +$6, so a caller writing
    heights back into a cell can use the position directly. Use
    FACE_ORDER to walk them as a polygon instead.
    """
    stagger = row % 2
    # Built in WORD order, so index 0 is +$0 and index 3 is +$6. A list
    # assigned through the WORD_ names read better and typed worse: the
    # placeholder made it a list of None as far as a checker could see.
    return (
        (row + 1, col + stagger),  # +$0 south
        (row, col),  # +$2 west
        (row - 1, col + stagger),  # +$4 north
        (row, col + 1),  # +$6 east
    )


def cell_world(row, col):
    """A cell's center in WORLD space, where the grid is square.

    The painter indexes cells by (sum, r), which is a sheared storage
    layout, not a shape. Inverting its own arithmetic recovers the
    square grid underneath:

        sum = x + y - origin       ->  x + y = row + origin
        r   = (skew - x) + sum>>1  ->  x = skew + (row >> 1) - r

    with origin and skew both the band top plus 21, which cancels to a
    constant translation and is dropped here. So increasing the row
    walks the world diagonal (1, 1) and increasing the column walks
    (-1, 1): the two diagonals an isometric camera turns into screen
    down and screen right.
    """
    return (row // 2 - col, (row + 1) // 2 + col)


def corner_position(params, row, k, height=0):
    """Where a corner sits in world space, as (x, y, z).

    WORLD SPACE, NOT SCREEN SPACE, and the distinction is the whole
    reason this function was rewritten. An earlier version laid the
    cells out as diamonds directly, staggering odd rows into a
    quincunx, which drew correctly from straight above and was wrong
    for every other purpose: a pre-projected grid is SHEARED, so its
    face normals are not the terrain's normals, and anything that
    lights it is lighting a shape the game does not have.

    The diamonds belong to the camera. Here a cell is a unit square and
    its corners sit at half-integers, so a sun lamp computes the same
    shading Atari's renderer would have, and the 2:1 projection is the
    orthographic camera's business: see view.py.

    A corner is identified by the cell whose WEST corner it is, which
    is `cell_corners`'s own naming, so this is that cell's center
    offset by (+1/2, -1/2). The identity holds for corners reached as a
    north, south or east corner instead, which the tests check.
    """
    cx, cy = cell_world(row, k)
    x = (cx + 0.5) * params.cell_size
    y = (cy - 0.5) * params.cell_size
    return (x, y, height * params.height_scale * params.cell_size)
