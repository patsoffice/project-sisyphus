"""The camera and light that make the lattice look like the game.

Marble Madness is drawn in a 2:1 dimetric projection: a cell's diamond
is twice as wide as it is tall. The arcade art was ray traced and
stored as predrawn tiles, so these settings are not a style, they are
an attempt to stand where Atari's renderer stood.

THE ANGLE IS DERIVED, NOT COPIED. For an orthographic camera at
elevation phi above the horizon, a square on the ground keeps its
horizontal extent and has its vertical extent scaled by sin(phi).
Turned 45 degrees to the view it reads as a diamond of width sqrt(2)
and height sqrt(2) * sin(phi), so

    width / height = 1 / sin(phi)

A 2:1 diamond therefore wants sin(phi) = 1/2, phi = 30 degrees above
the horizon. Blender's camera looks down -Z at a rotation of zero and
along the horizon at 90, so that is a rotation of 60 degrees about X,
with 45 about Z to face the corner. TRUE isometric would be
sin(phi) = 1/sqrt(3), phi = 35.26, a rotation of 54.736 - and it is
NOT what this game uses, which is why the number is spelled out here
rather than reached for.

LIGHTING, from the reference art: platform tops read bright, vertical
sides much darker, and slopes a shade between. There are no cast
shadows and no ambient occlusion anywhere in it. That is the same
constraint the tile pipeline arrives at from the other direction,
since a cell's pixels have to be a pure function of its own corner
heights or the slice cannot dedup. A single sun with shadows off
gives exactly that.

WHAT IS NOT SETTLED is the sun's azimuth. The art has tops bright and
verticals dark, which pins the elevation close to vertical and leaves
the compass bearing underdetermined at the resolution of a level map.
Reading it properly means decoding the tile art out of the graphics
ROMs and matching a known tile, which is project-sisyphus-hame's
neighborhood. The default below is a declared guess.
"""

import math

import bpy

CAMERA_NAME = "sis_camera"
SUN_NAME = "sis_sun"

# sin(phi) = 1/2 for a 2:1 diamond; Blender measures from straight down.
DIMETRIC_X_DEG = 60.0
DIMETRIC_Z_DEG = 45.0

# True isometric, for comparison only. Not what Marble Madness uses.
TRUE_ISO_X_DEG = math.degrees(math.atan(math.sqrt(2.0)))

# A GUESS, per the module docstring. Near vertical so tops stay bright,
# tipped toward the viewer so slopes separate from flats.
SUN_X_DEG = 35.0
SUN_Z_DEG = 45.0

# Hard light, no penumbra: the art has no soft edges to reproduce.
SUN_ANGLE_DEG = 0.0
SUN_ENERGY = 3.0


def ensure_camera(scene=None):
    """Create or refresh the dimetric camera and make it the scene's."""
    scene = scene or bpy.context.scene
    cam = bpy.data.objects.get(CAMERA_NAME)
    if cam is None:
        data = bpy.data.cameras.new(CAMERA_NAME)
        cam = bpy.data.objects.new(CAMERA_NAME, data)
        scene.collection.objects.link(cam)

    cam.data.type = "ORTHO"
    cam.rotation_euler = (
        math.radians(DIMETRIC_X_DEG),
        0.0,
        math.radians(DIMETRIC_Z_DEG),
    )
    scene.camera = cam
    return cam


def ensure_sun(scene=None):
    """Create or refresh the sun. Shadows OFF, deliberately."""
    scene = scene or bpy.context.scene
    sun = bpy.data.objects.get(SUN_NAME)
    if sun is None:
        data = bpy.data.lights.new(SUN_NAME, type="SUN")
        sun = bpy.data.objects.new(SUN_NAME, data)
        scene.collection.objects.link(sun)

    sun.data.energy = SUN_ENERGY
    sun.data.angle = math.radians(SUN_ANGLE_DEG)
    # A cast shadow would make a cell's pixels depend on its neighbors,
    # and the tile slice would stop deduping. Not a preference.
    sun.data.use_shadow = False
    sun.rotation_euler = (math.radians(SUN_X_DEG), 0.0, math.radians(SUN_Z_DEG))
    return sun


def frame(obj, cam=None, margin=1.05):
    """Point the camera at an object and widen it until the object fits.

    Works in the CAMERA'S OWN basis rather than on the world bounding
    box: under an orthographic projection what has to fit is the
    object's extent across the view plane, and a world-space box
    overestimates that badly for a long diagonal field, which is
    exactly the shape a level is.
    """
    cam = cam or ensure_camera()
    basis = cam.rotation_euler.to_matrix()
    right, up, back = basis.col[0], basis.col[1], basis.col[2]

    world = [obj.matrix_world @ v.co for v in obj.data.vertices]
    if not world:
        return cam

    us = [v.dot(right) for v in world]
    vs = [v.dot(up) for v in world]
    ws = [v.dot(back) for v in world]
    center = (
        right * ((min(us) + max(us)) / 2.0)
        + up * ((min(vs) + max(vs)) / 2.0)
        + back * ((min(ws) + max(ws)) / 2.0)
    )

    scene = bpy.context.scene
    aspect = scene.render.resolution_x / max(1, scene.render.resolution_y)
    span_u = (max(us) - min(us)) * margin
    span_v = (max(vs) - min(vs)) * margin
    cam.data.ortho_scale = max(span_u, span_v * aspect)

    # Stand off beyond the far extent so nothing clips, which an
    # orthographic camera makes free: distance does not change scale.
    depth = (max(ws) - min(ws)) + cam.data.ortho_scale
    cam.location = center + back * depth
    cam.data.clip_start = 0.01
    cam.data.clip_end = depth * 2.0 + cam.data.ortho_scale
    return cam


def setup(obj=None):
    """Camera and sun together, framed on `obj` when one is given."""
    cam = ensure_camera()
    sun = ensure_sun()
    if obj is not None:
        frame(obj, cam)
    return cam, sun
