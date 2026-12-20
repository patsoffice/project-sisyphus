"""Headless check that the addon registers and builds a real lattice.

Run with:  blender --background --factory-startup \
               --python blender/tests/smoke_addon.py

This is the half of the plugin that test_lattice.py cannot reach: the
mesh really gets built, the attributes really exist, the Geometry Nodes
group really links up, and the cells and corners come out at the counts
the painter implies. Headless, so project-sisyphus-nv98's round trip
can gate on the same path rather than on somebody looking at a viewport.
"""

import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))

import sisyphus_level as addon  # noqa: E402
from sisyphus_level import lattice, mesh, nodes  # noqa: E402

# A short level, so the smoke test stays quick. The painter's own count
# for these rows: 8 rows alternating 22 and 21.
ROWS = 8
CELLS = 4 * 22 + 4 * 21

failures = []


def check(name, got, want):
    if got != want:
        failures.append(f"{name}: got {got!r}, want {want!r}")


def check_true(name, cond):
    if not cond:
        failures.append(name)


def main():
    addon.register()

    scene = bpy.context.scene
    scene.sis_level.rows = ROWS

    bpy.ops.sis.generate_lattice()
    obj = bpy.context.view_layer.objects.active

    params = scene.sis_level.as_params()
    check("cells", len(obj.data.polygons), CELLS)
    check(
        "cells agree with lattice", len(obj.data.polygons), lattice.cell_count(params)
    )
    check("corners", len(obj.data.vertices), len(lattice.corners(params)))

    # Every cell is a quad, which is what a diamond with four corners
    # has to be. A stray triangle means a corner collapsed.
    check("all quads", {len(p.vertices) for p in obj.data.polygons}, {4})

    # The attributes the rest of the pipeline reads by name.
    check("height attr", mesh.HEIGHT_ATTR in obj.data.attributes, True)
    check("height is int", obj.data.attributes[mesh.HEIGHT_ATTR].data_type, "INT")
    check("height on points", obj.data.attributes[mesh.HEIGHT_ATTR].domain, "POINT")
    check("status attr", mesh.STATUS_ATTR in obj.data.attributes, True)

    # The displacement modifier, and that it is wired to the group.
    modifier = obj.modifiers.get(nodes.MODIFIER_NAME)
    check("modifier present", modifier is not None, True)
    if modifier is not None:
        check("modifier group", modifier.node_group.name, nodes.GROUP_NAME)

    # The base mesh is FLAT. Heights live in the attribute, so every
    # vertex Z must be zero no matter what the attribute holds.
    heights = [1] * len(obj.data.vertices)
    mesh.write_heights(obj, heights)
    check("base mesh stays flat", {round(v.co.z, 6) for v in obj.data.vertices}, {0.0})
    check("heights read back", mesh.read_heights(obj)[:4], [1, 1, 1, 1])

    # Generating twice must not fail or share a mesh.
    bpy.ops.sis.generate_lattice()
    second = bpy.context.view_layer.objects.active
    check("second object is new", second is not obj, True)
    check(
        "group is reused",
        len([g for g in bpy.data.node_groups if g.name.startswith(nodes.GROUP_NAME)]),
        1,
    )

    # The view: an orthographic 2:1 dimetric camera and a sun whose
    # shadows are OFF. A cast shadow makes a cell's pixels depend on
    # its neighbors, and the tile slice stops deduping, so this is a
    # correctness setting and belongs in a gate.
    import math

    from sisyphus_level import view

    bpy.ops.sis.setup_view()
    cam = bpy.data.objects.get(view.CAMERA_NAME)
    sun = bpy.data.objects.get(view.SUN_NAME)
    check("camera exists", cam is not None, True)
    check("sun exists", sun is not None, True)
    if cam is not None:
        check("camera is orthographic", cam.data.type, "ORTHO")
        check("scene camera", bpy.context.scene.camera, cam)
        degs = [round(math.degrees(a), 3) for a in cam.rotation_euler]
        check("dimetric angles", degs, [view.DIMETRIC_X_DEG, 0.0, view.DIMETRIC_Z_DEG])
        check_true("object fits the frame", cam.data.ortho_scale > 0.0)
    if sun is not None:
        check("sun casts no shadow", sun.data.use_shadow, False)

    # THE HEIGHT SCALE MUST REACH THE NODE GROUP. Returning a cached
    # group unchanged meant changing the scale did nothing, silently,
    # and a setting that looks live and is not is worse than none.
    nodes.ensure_group(0.25)
    math_node = next(
        n for n in bpy.data.node_groups[nodes.GROUP_NAME].nodes if n.type == "MATH"
    )
    check("scale reaches the group", round(math_node.inputs[1].default_value, 6), 0.25)

    addon.unregister()

    if failures:
        for f in failures:
            print(f"smoke_addon: FAIL: {f}")
        return 1
    print(
        f"smoke_addon ok: {CELLS} cells, {len(obj.data.vertices)} corners, "
        f"attributes and displacement wired"
    )
    return 0


sys.exit(main())
