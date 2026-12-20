"""The N-panel. Deliberately thin: parameters, then the one operator."""

import bpy


class SIS_PT_level(bpy.types.Panel):
    bl_idname = "SIS_PT_level"
    bl_label = "Sisyphus Level"
    bl_space_type = "VIEW_3D"
    bl_region_type = "UI"
    bl_category = "Marble"

    def draw(self, context):
        layout = self.layout
        props = context.scene.sis_level

        col = layout.column(align=True)
        col.prop(props, "rows")
        col.prop(props, "columns")

        box = layout.box()
        box.label(text="Display only")
        col = box.column(align=True)
        col.prop(props, "col_pitch")
        col.prop(props, "row_pitch")
        col.prop(props, "height_scale")

        layout.operator("sis.generate_lattice", icon="GRID")


CLASSES = (SIS_PT_level,)
