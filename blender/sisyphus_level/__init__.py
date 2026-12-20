"""Marble Madness level authoring for Blender.

The modeling front end for the pipeline in docs/level-editor.md: this
addon owns geometry, and the Rust tooling owns validation and
compilation. Nothing here knows the classifier's behavior, the strip
and stream encoding, the key table, or any ROM address. All of that is
still changing in the port, and none of it belongs on this side of the
boundary.

What it does know is the lattice, and it takes that as parameters
rather than constants so a revision to them costs no edit here.

IMPORTING THIS PACKAGE MUST NOT REQUIRE BLENDER, which is why `bpy` and
the operator modules are imported inside register() rather than at the
top. `lattice` is deliberately bpy-free so the geometry can be checked
under plain python3 and reused by host tooling, and a package whose
__init__ reached for bpy would take that away from it: `from
sisyphus_level import lattice` would execute ops.py and fail outside
Blender. blender/tests/test_lattice.py imports through the package on
purpose, so that property is tested rather than assumed.
"""

_CLASSES = []


def _modules():
    from . import ops, panels, props

    return (props, ops, panels)


def register():
    import bpy

    from . import props

    for module in _modules():
        for cls in module.CLASSES:
            bpy.utils.register_class(cls)
            _CLASSES.append(cls)
    bpy.types.Scene.sis_level = bpy.props.PointerProperty(type=props.SisLevelProps)


def unregister():
    import bpy

    if hasattr(bpy.types.Scene, "sis_level"):
        del bpy.types.Scene.sis_level
    for cls in reversed(_CLASSES):
        bpy.utils.unregister_class(cls)
    _CLASSES.clear()
