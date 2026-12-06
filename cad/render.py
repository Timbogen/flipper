# Renders the concept housing exported by housing_concept.py.
#
#   Blender -b -P cad/render.py -- <variant> <screen-image> <output.png>

import math
import os
import sys

import bpy
import numpy as np

variant, screen_img, out_png = sys.argv[sys.argv.index("--") + 1:][:3]
here = os.path.dirname(os.path.abspath(__file__))
build = os.path.join(here, "build", variant)
width, length, h_front, h_back = [float(v) for v in open(os.path.join(build, "size.txt")).read().split()]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
S = 0.001  # model is in mm, Blender scene in metres


def material(name, color, rough=0.5):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Roughness"].default_value = rough
    return m


def load(name, mat, smooth=True):
    bpy.ops.wm.stl_import(filepath=os.path.join(build, name + ".stl"), global_scale=S)
    ob = bpy.context.selected_objects[0]
    ob.data.materials.append(mat)
    if smooth:
        bpy.ops.object.shade_auto_smooth(angle=math.radians(35))
    return ob


# Black PETG housing, white arcade buttons. "black.stl" holds the button bezels and the display glass.
load("body", material("black_petg", (0.03, 0.03, 0.032), 0.45))
load("black", material("glass_and_bezels", (0.012, 0.012, 0.014), 0.25))
load("caps", material("white_buttons", (0.85, 0.85, 0.83), 0.35))

# Screen: the game frame fitted to the panel width (nearest-neighbour), anchored at the bottom.
src = bpy.data.images.load(screen_img)
sw, sh = src.size
spx = np.array(src.pixels[:], dtype=np.float32).reshape(sh, sw, 4)
tw = 600
th = int(round(tw * length / width * 0.94))
k = tw / sw
ys = np.minimum((np.arange(int(sh * k)) / k).astype(int), sh - 1)
xs = np.minimum((np.arange(tw) / k).astype(int), sw - 1)
scaled = spx[ys][:, xs]
canvas = np.zeros((th, tw, 4), dtype=np.float32)
canvas[..., 3] = 1
rows = min(th, scaled.shape[0])
canvas[:rows] = scaled[:rows]
tex = bpy.data.images.new("screen", tw, th)
tex.pixels = canvas.ravel()

screen = load("screen", bpy.data.materials.new("screen"), smooth=False)
m = screen.data.materials[0]
m.use_nodes = True
nt = m.node_tree
nt.nodes.clear()
coord = nt.nodes.new("ShaderNodeTexCoord")
img = nt.nodes.new("ShaderNodeTexImage")
img.image = tex
img.interpolation = "Closest"
img.extension = "EXTEND"
emit = nt.nodes.new("ShaderNodeEmission")
emit.inputs["Strength"].default_value = 1.2
out = nt.nodes.new("ShaderNodeOutputMaterial")
nt.links.new(coord.outputs["Generated"], img.inputs["Vector"])
nt.links.new(img.outputs["Color"], emit.inputs["Color"])
nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])

# Table top, lights, camera
bpy.ops.mesh.primitive_plane_add(size=6, location=(0, 0, 0))
bpy.context.object.data.materials.append(material("table", (0.42, 0.40, 0.38), 0.6))

world = bpy.data.worlds.new("w")
world.use_nodes = True
world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.75, 0.77, 0.8, 1)
world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.25
scene.world = world

for loc, energy, size in [((-0.45, -0.35, 0.6), 9, 0.5), ((0.5, 0.1, 0.5), 4, 0.6), ((0.0, 0.6, 0.4), 3, 0.4)]:
    bpy.ops.object.light_add(type="AREA", location=loc)
    light = bpy.context.object
    light.data.energy = energy
    light.data.size = size
    c = light.constraints.new("TRACK_TO")
    c.track_axis, c.up_axis = "TRACK_NEGATIVE_Z", "UP_Y"
    bpy.ops.object.empty_add(location=(0, length * S / 2, 0.03))
    c.target = bpy.context.object

bpy.ops.object.empty_add(location=(0, length * S * 0.42, 0.025))
aim = bpy.context.object
bpy.ops.object.camera_add(location=(-0.30, -0.36, 0.36))
cam = bpy.context.object
cam.data.lens = 55
c = cam.constraints.new("TRACK_TO")
c.track_axis, c.up_axis = "TRACK_NEGATIVE_Z", "UP_Y"
c.target = aim
scene.camera = cam

scene.render.engine = "CYCLES"
scene.cycles.samples = 96
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y = 1400, 1000
scene.render.filepath = out_png
bpy.ops.render.render(write_still=True)
