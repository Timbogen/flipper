# Concept model of the flipper housing. Not printable yet: it is a solid block
# with the visible features, used only for preview renders.
#
# Run with FreeCAD's command-line binary:
#   VARIANT=9.3 freecadcmd cad/housing_concept.py
# Writes one STL per colour group to cad/build/<variant>/.

import math
import os

import FreeCAD as App
import MeshPart
import Part

V = App.Vector

# Display glass and picture sizes in mm (long side, short side), from the sellers' spec pages.
VARIANTS = {
    # VIEWE UEDX60160093L-HMD-H, non-touch: outline 231 x 89 x 7.3, active 221.18 x 82.94
    "9.3": dict(glass=(231.0, 89.0), picture=(221.18, 82.94)),
    "10.4": dict(glass=(260.0, 120.0), picture=(236.0, 106.2)),
    # 12.3" HSD123KPW1-A30 bar panel (VS Display listing): outline 308.1 x 130, active 292.0 x 109.5
    "12.3": dict(glass=(308.1, 130.0), picture=(292.0, 109.5)),
}
variant = os.environ.get("VARIANT", "9.3")
d = VARIANTS[variant]
glass_l, glass_w = d["glass"]
pic_l, pic_w = d["picture"]

MARGIN = 6.0          # housing rim around the glass
H_FRONT, H_BACK = 46.0, 78.0
GLASS_T = 1.5
BTN_HOLE = 24.0       # standard 24 mm arcade button

width = glass_w + 2 * MARGIN
slope_len = glass_l + 2 * MARGIN
angle = math.asin((H_BACK - H_FRONT) / slope_len)
length = slope_len * math.cos(angle)

out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build", variant)
os.makedirs(out_dir, exist_ok=True)


def on_top(shape):
    """Move a shape modelled on a flat top (z=0 is the surface) onto the sloped top."""
    s = shape.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), math.degrees(angle))
    s.translate(V(0, 0, H_FRONT))
    return s


def box(w, l, z0, z1, y0):
    return Part.makeBox(w, l, z1 - z0, V(-w / 2, y0, z0))


def cyl(r, h, pos, axis):
    return Part.makeCylinder(r, h, V(*pos), V(*axis))


# Body: wedge, rounded vertical corners
profile = [V(-width / 2, 0, 0), V(-width / 2, length, 0), V(-width / 2, length, H_BACK),
           V(-width / 2, 0, H_FRONT), V(-width / 2, 0, 0)]
body = Part.Face(Part.makePolygon(profile)).extrude(V(width, 0, 0))
vertical = [e for e in body.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.99]
body = body.makeFillet(8, vertical)
body = body.cut(on_top(box(glass_w + 0.6, glass_l + 0.6, -GLASS_T, 10, MARGIN - 0.3)))

glass = on_top(box(glass_w, glass_l, -GLASS_T, 0, MARGIN))
screen = on_top(box(pic_w, pic_l, 0, 0.1, MARGIN + (glass_l - pic_l) / 2))

black, caps = [glass], []
btn_z = H_FRONT / 2

# One arcade flipper button per side, far enough back to clear the front buttons (see fit_check.py)
for side in (-1, 1):
    for y in (55,):
        x = side * width / 2
        body = body.cut(cyl(BTN_HOLE / 2, 20, (x, y, btn_z), (-side, 0, 0)))
        black.append(cyl(14, 3, (x, y, btn_z), (side, 0, 0)))                 # bezel ring
        caps.append(cyl(10, 6.5, (x, y, btn_z), (side, 0, 0)))

# Front: start button left, launch button right
for fx in (-width * 0.22, width * 0.22):
    body = body.cut(cyl(BTN_HOLE / 2, 20, (fx, 0, btn_z), (0, 1, 0)))
    black.append(cyl(14, 3, (fx, 0, btn_z), (0, -1, 0)))
    caps.append(cyl(10, 6.5, (fx, 0, btn_z), (0, -1, 0)))


def export(name, shapes):
    comp = shapes if isinstance(shapes, Part.Shape) else Part.makeCompound(shapes)
    mesh = MeshPart.meshFromShape(Shape=comp, LinearDeflection=0.05, AngularDeflection=0.2)
    mesh.write(os.path.join(out_dir, name + ".stl"))


export("body", body)
export("black", black)
export("caps", caps)
export("screen", screen)
with open(os.path.join(out_dir, "size.txt"), "w") as f:
    f.write("%.1f %.1f %.1f %.1f\n" % (width, length, H_FRONT, H_BACK))
print("variant %s: housing %.0f x %.0f mm, %.0f to %.0f mm high" % (variant, width, length, H_FRONT, H_BACK))
