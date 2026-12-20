"""The level's own parameters, as scene properties.

READ, DO NOT HARDCODE. The port is still moving, so the lattice shape
is data the addon is given rather than a constant it carries. `rows` is
per level (the header's +$18), and `columns` comes from the painter's
range test and would change only if the port's reading of it changed,
which is exactly the churn worth absorbing here.

`cell_size` is a world unit and `height_scale` is how tall one height
step stands beside it. That RATIO is a guess: how a height unit relates
to a cell's footprint is not established, and is part of what
project-sisyphus-hame has to measure. Nothing exported depends on
either, since the exported height is the integer in the attribute.
"""

import bpy

from . import lattice


class SisLevelProps(bpy.types.PropertyGroup):
    rows: bpy.props.IntProperty(
        name="Rows",
        description="Level height in rows, the header's +$18",
        default=0xA0,
        min=1,
        soft_max=0x400,
    )
    columns: bpy.props.IntProperty(
        name="Columns",
        description="Cells in an even row; an odd row holds one fewer",
        default=lattice.COLUMNS,
        min=2,
        soft_max=64,
    )
    cell_size: bpy.props.FloatProperty(
        name="Cell Size",
        description="A cell is a square of this size in world space",
        default=1.0,
        min=0.01,
    )
    height_scale: bpy.props.FloatProperty(
        name="Height Scale",
        description="How tall one height step stands; unmeasured, a guess",
        default=0.125,
        min=0.001,
    )

    def as_params(self):
        """The plain dataclass the bpy-free lattice module works in."""
        return lattice.LatticeParams(
            rows=self.rows,
            columns=self.columns,
            cell_size=self.cell_size,
            height_scale=self.height_scale,
        )


CLASSES = (SisLevelProps,)
