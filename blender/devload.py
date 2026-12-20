"""Run the addon out of the repo, with nothing installed.

In a RUNNING Blender: open this file in the Text Editor and press Run
Script (Alt+P). The panel appears in the 3D view sidebar (N) under
"Sisyphus Level", in the "Marble" tab.

From a terminal instead:

    blender --python blender/devload.py
    blender --python blender/devload.py -- --demo

NOT AN INSTALL. It puts this directory on sys.path and calls
register(), so the files stay where git keeps them. Installing properly
means zipping sisyphus_level/ and using Preferences > Add-ons > Install
from Disk, which copies the files and takes them out of the edit loop.

SAFE TO RUN AGAIN, which is the point in a live session: it unregisters
first, then RELOADS every submodule, then registers. So editing
lattice.py and pressing Run Script again picks the edit up, where a
plain re-run would quietly keep Python's cached copy and leave you
debugging code that is no longer on disk.

The demo terraces a lattice, which is the one check a headless test
cannot make: that the Geometry Nodes displacement really moves the
surface, in visible integer steps, while the base mesh stays flat. From
the Python Console:

    import devload; devload.demo()
"""

import importlib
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

# A terrace every few rows, so the quantization reads as steps rather
# than as a smooth ramp.
DEMO_ROWS_PER_STEP = 4
DEMO_STEP_HEIGHT = 2

# Dependency order: each reloads before anything that imports it.
SUBMODULES = ("lattice", "mesh", "nodes", "props", "ops", "panels")


def demo():
    """Build a lattice and terrace it, for looking at."""
    scene = bpy.context.scene
    scene.sis_level.rows = DEMO_ROWS
    bpy.ops.sis.generate_lattice()

    obj = bpy.context.view_layer.objects.active
    params = scene.sis_level.as_params()
    # CLAMPED AT ZERO because the corner rows overhang the cells by one
    # at each end, so the first is row -1, and Python floors -1 // 4 to
    # -1 rather than toward zero. Unclamped, the demo grew a lip hanging
    # below the field, which looked like a lattice bug and was not one.
    heights = [
        max(0, (row // DEMO_ROWS_PER_STEP) * DEMO_STEP_HEIGHT)
        for row, _k in lattice.corners(params)
    ]
    mesh.write_heights(obj, heights)
    print(f"devload: demo built, {len(obj.data.polygons)} cells terraced")
    return obj


def reload_addon():
    """Unregister, pick up edits from disk, register again.

    UNREGISTER BEFORE RELOADING. The package tracks its registered
    classes in a module-level list, and reloading it first would throw
    that list away while the classes were still registered, so the next
    register() would hit Blender's duplicate-class error.
    """
    sisyphus_level.unregister()
    for name in SUBMODULES:
        module = sys.modules.get(f"sisyphus_level.{name}")
        if module is not None:
            importlib.reload(module)
    importlib.reload(sisyphus_level)
    sisyphus_level.register()


def main():
    reload_addon()
    print("devload: registered. 3D view sidebar (N) -> Sisyphus Level")

    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    if "--demo" in argv:
        demo()


main()
