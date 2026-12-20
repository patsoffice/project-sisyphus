"""Operators. One so far: generate the lattice.

Import, export, validate and the two render operators each arrive with
their own issue; see docs/level-editor.md for the full surface and why
the render preset is owned by the addon rather than the author.
"""

import bpy

from . import mesh, nodes


class SIS_OT_generate_lattice(bpy.types.Operator):
    bl_idname = "sis.generate_lattice"
    bl_label = "Generate Lattice"
    bl_description = "Build the cell lattice and its height attribute"
    bl_options = {"REGISTER", "UNDO"}

    def execute(self, context):
        props = context.scene.sis_level
        params = props.as_params()
        obj = mesh.build(params)
        nodes.attach(obj, params.height_scale)

        for other in context.selected_objects:
            other.select_set(False)
        obj.select_set(True)
        context.view_layer.objects.active = obj

        self.report(
            {"INFO"},
            f"{len(obj.data.polygons)} cells, {len(obj.data.vertices)} corners",
        )
        return {"FINISHED"}


CLASSES = (SIS_OT_generate_lattice,)
