"""Operators: generate the lattice, and set up the view it is seen in.

Import, export, validate, the height editing tools
(project-sisyphus-3hnw) and the two render operators each arrive with
their own issue; see docs/level-editor.md for the full surface.
"""

import bpy

from . import mesh, nodes, view


class SIS_OT_generate_lattice(bpy.types.Operator):
    bl_idname = "sis.generate_lattice"
    bl_label = "Generate Lattice"
    bl_description = "Build the cell lattice and its height attribute"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        props = context.scene.sis_level
        params = props.as_params()
        obj = mesh.build(params)
        nodes.attach(obj, params.height_scale * params.cell_size)

        for other in context.selected_objects:
            other.select_set(False)
        obj.select_set(True)
        context.view_layer.objects.active = obj

        self.report(
            {"INFO"},
            f"{len(obj.data.polygons)} cells, {len(obj.data.vertices)} corners",
        )
        return {"FINISHED"}


class SIS_OT_setup_view(bpy.types.Operator):
    bl_idname = "sis.setup_view"
    bl_label = "Set Up View"
    bl_description = (
        "Orthographic 2:1 dimetric camera and a shadowless sun, framed "
        "on the active lattice"
    )
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        obj = context.view_layer.objects.active
        target = obj if obj is not None and obj.type == "MESH" else None
        cam, _sun = view.setup(target)
        self.report(
            {"INFO"},
            f"camera {view.DIMETRIC_X_DEG:g}/{view.DIMETRIC_Z_DEG:g} deg, "
            f"ortho scale {cam.data.ortho_scale:.2f}",
        )
        return {"FINISHED"}


CLASSES = (SIS_OT_generate_lattice, SIS_OT_setup_view)
