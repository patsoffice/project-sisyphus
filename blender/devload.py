"""Run the addon out of the repo, with nothing installed.

    blender --python blender/devload.py
    blender --python blender/devload.py -- --demo

NOT AN INSTALL. It puts this directory on sys.path and calls
register(), so the panel appears in a normal Blender session while the
files stay where git keeps them and an edit needs only a relaunch.
Installing it properly means zipping sisyphus_level/ and using
Preferences > Add-ons > Install from Disk, which copies the files and
takes them out of the edit loop.

`--demo` also builds a lattice and terraces it, which is the one check
a headless test cannot make: that the Geometry Nodes displacement
actually moves the surface, and in visible integer steps. The base mesh
stays flat either way, since the heights live in the attribute.
"""

import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import sisyphus_level  # noqa: E402
from sisyphus_level import lattice, mesh  # noqa: E402

# Short enough to orbit around while checking the shape by eye.
DEMO_ROWS = 48

# A terrace every few rows, so the quantization is visible rather than
# reading as a smooth ramp.
DEMO_ROWS_PER_STEP = 4
DEMO_STEP_HEIGHT = 2


def demo():
    """Build a lattice and terrace it, for looking at."""
    scene = bpy.context.scene
    scene.sis_level.rows = DEMO_ROWS
    bpy.ops.sis.generate_lattice()

    obj = bpy.context.view_layer.objects.active
    params = scene.sis_level.as_params()
    heights = [
        (row // DEMO_ROWS_PER_STEP) * DEMO_STEP_HEIGHT
        for row, _k in lattice.corners(params)
    ]
    mesh.write_heights(obj, heights)
    print(f"devload: demo built, {len(obj.data.polygons)} cells terraced")


def main():
    sisyphus_level.register()
    print("devload: registered. 3D view sidebar (N) -> Sisyphus Level")

    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    if "--demo" in argv:
        demo()


main()
