"""The level's own parameters, as scene properties.

READ, DO NOT HARDCODE. The port is still moving, so the lattice shape
is data the addon is given rather than a constant it carries. `rows`
is per level (the header's +$18), and `columns` comes from the
painter's range test and would change only if the port's reading of it
changed, which is exactly the churn worth absorbing here.

The pitches and the height scale are DISPLAY ONLY and never reach an
export. The real pixel footprint of a cell is unmeasured; see
project-sisyphus-hame.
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
    col_pitch: bpy.props.FloatProperty(
        name="Column Pitch", description="Display only", default=1.0, min=0.01
    )
    row_pitch: bpy.props.FloatProperty(
        name="Row Pitch", description="Display only", default=0.25, min=0.01
    )
    height_scale: bpy.props.FloatProperty(
        name="Height Scale",
        description="Display only; never reaches an export",
        default=0.125,
        min=0.001,
    )

    def as_params(self):
        """The plain dataclass the bpy-free lattice module works in."""
        return lattice.LatticeParams(
            rows=self.rows,
            columns=self.columns,
            col_pitch=self.col_pitch,
            row_pitch=self.row_pitch,
            height_scale=self.height_scale,
        )


CLASSES = (SisLevelProps,)
