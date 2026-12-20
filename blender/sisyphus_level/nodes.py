"""The Geometry Nodes group that displaces the surface by the attribute.

One node group, one job: read the named integer height attribute and
set Z from it. It exists so the viewport shows the QUANTIZED field and
nothing else, which is the invariant mesh.py's docstring is about.

Kept deliberately small. Anything cleverer here (smoothing, subdivision,
a prettier surface) would put a surface on screen that the game will not
draw, which is the one thing this addon must not do.
"""

import bpy

from .mesh import HEIGHT_ATTR

GROUP_NAME = "sis_height_displace"
MODIFIER_NAME = "sis_height"


def _set_scale(group, height_scale):
    """Write the multiplier into an existing group.

    SEPARATE, because returning a cached group unchanged was a bug:
    changing Height Scale after the first generate did nothing at all,
    silently, since the group already existed and kept whatever scale
    it was built with. A setting that looks live and is not is worse
    than one that is absent.
    """
    node = next(n for n in group.nodes if n.type == "MATH")
    node.inputs[1].default_value = height_scale


def ensure_group(height_scale):
    """Create the displacement node group, or refresh the existing one."""
    existing = bpy.data.node_groups.get(GROUP_NAME)
    if existing is not None:
        _set_scale(existing, height_scale)
        return existing

    group = bpy.data.node_groups.new(GROUP_NAME, "GeometryNodeTree")
    group.interface.new_socket(
        "Geometry", in_out="INPUT", socket_type="NodeSocketGeometry"
    )
    group.interface.new_socket(
        "Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry"
    )

    nodes = group.nodes
    links = group.links

    group_in = nodes.new("NodeGroupInput")
    group_out = nodes.new("NodeGroupOutput")
    named = nodes.new("GeometryNodeInputNamedAttribute")
    scale = nodes.new("ShaderNodeMath")
    combine = nodes.new("ShaderNodeCombineXYZ")
    set_pos = nodes.new("GeometryNodeSetPosition")

    named.data_type = "INT"
    named.inputs["Name"].default_value = HEIGHT_ATTR
    scale.operation = "MULTIPLY"
    scale.inputs[1].default_value = height_scale

    group_in.location = (-600, 0)
    named.location = (-600, -160)
    scale.location = (-400, -160)
    combine.location = (-220, -160)
    set_pos.location = (-40, 0)
    group_out.location = (160, 0)

    links.new(named.outputs["Attribute"], scale.inputs[0])
    links.new(scale.outputs["Value"], combine.inputs["Z"])
    links.new(group_in.outputs[0], set_pos.inputs["Geometry"])
    links.new(combine.outputs["Vector"], set_pos.inputs["Offset"])
    links.new(set_pos.outputs["Geometry"], group_out.inputs[0])
    return group


def attach(obj, height_scale):
    """Put the displacement modifier on an object, idempotently."""
    group = ensure_group(height_scale)
    modifier = obj.modifiers.get(MODIFIER_NAME)
    if modifier is None:
        modifier = obj.modifiers.new(MODIFIER_NAME, "NODES")
    modifier.node_group = group
    return modifier
