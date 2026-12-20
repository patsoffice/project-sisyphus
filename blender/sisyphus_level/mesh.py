"""Build the authoring mesh: fixed topology, heights in an attribute.

THE HEIGHTS ARE NOT IN THE VERTICES. The base mesh is generated flat
and never moves; the height field is an INTEGER ATTRIBUTE on its
points, and nodes.py displaces the displayed surface from that.

That is not a style preference, it is what makes two invariants
structural instead of policed:

  - XY CANNOT DRIFT. The lattice is generated once and nothing the
    author does to the attribute can move a point off it. With heights
    as vertex positions, a stray grab moves a point off the lattice and
    something has to notice.
  - WHAT YOU SEE IS THE QUANTIZED FIELD. The displacement IS the
    attribute, so there is no smooth surface to render by accident.
    Sculpting smooth and quantizing on the way out renders one surface
    while the physics uses another, and the marble does not go where
    the picture says.

The attribute is INT, not FLOAT, because a corner height is a word in
the cell and a byte in the stream. A float attribute would let 3.5 be
stored, and nothing would reject it until export.
"""

import bpy

from . import lattice

# The attribute the whole addon reads and writes. Named, not indexed,
# so Geometry Nodes and the exporter agree without sharing code.
HEIGHT_ATTR = "sis_height"

# Validation feedback comes back from the Rust validator as a second
# attribute, so the plugin can color problem cells without knowing why
# they are problems. Created empty here; project-sisyphus-nv98 fills it.
STATUS_ATTR = "sis_status"


def build(params, name="sis_level"):
    """Create the lattice mesh and its attributes, and return the object.

    Faces are the cells and points are the corners, so a cell's four
    heights are its face's four corners, shared with its neighbors
    exactly as the painter shares them.
    """
    index = lattice.corner_index(params)
    verts = [
        lattice.corner_position(params, row, k) for row, k in lattice.corners(params)
    ]
    faces = [
        tuple(index[c] for c in _face_corners(row, col))
        for row, col in lattice.cells(params)
    ]

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()

    # INT, so a non-integer height cannot be stored in the first place.
    mesh.attributes.new(name=HEIGHT_ATTR, type="INT", domain="POINT")
    mesh.attributes.new(name=STATUS_ATTR, type="INT", domain="FACE")

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def _face_corners(row, col):
    """A cell's corners wound as a polygon rather than in word order."""
    corners = lattice.cell_corners(row, col)
    return [corners[w] for w in lattice.FACE_ORDER]


def read_heights(obj):
    """The height attribute as a list indexed by vertex."""
    attr = obj.data.attributes[HEIGHT_ATTR]
    return [p.value for p in attr.data]


def write_heights(obj, heights):
    """Set every point's height. `heights` is indexed by vertex."""
    attr = obj.data.attributes[HEIGHT_ATTR]
    if len(heights) != len(attr.data):
        raise ValueError(f"{len(heights)} heights for {len(attr.data)} points")
    for point, value in zip(attr.data, heights, strict=True):
        point.value = int(value)
