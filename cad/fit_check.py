# Rough interior fit check for the concept housing: models the parts inside as
# simple blocks (with room for their plugs) and reports any overlaps.
#
#   VARIANT=9.3 SIDE_Y=55 freecadcmd cad/fit_check.py
#
# Dimensions are from data sheets and typical part sizes, not measured parts.

import math
import os

import FreeCAD as App
import Part

V = App.Vector

PANEL = {"9.3": (231.0, 89.0, 7.3)}          # VIEWE UEDX60160093L outline: long, short, thickness
panel_l, panel_w, panel_t = PANEL[os.environ.get("VARIANT", "9.3")]
MARGIN, WALL = 6.0, 2.5
H_FRONT, H_BACK = 46.0, 78.0
width = panel_w + 2 * MARGIN
slope_len = panel_l + 2 * MARGIN
angle = math.asin((H_BACK - H_FRONT) / slope_len)
length = slope_len * math.cos(angle)
btn_z = H_FRONT / 2
side_y = float(os.environ.get("SIDE_Y", "55"))
front_x = width * 0.22

# Arcade button behind the wall: body plus microswitch, about 26 mm wide and 30 mm deep.
BTN_D, BTN_DEPTH = 26.0, 30.0


def block(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def under_top(thickness):
    """Slab just under the sloped top surface (display panel + glass)."""
    s = Part.makeBox(panel_w, panel_l, thickness, V(-panel_w / 2, MARGIN, -thickness - 1.5))
    s.rotate(V(0, 0, 0), V(1, 0, 0), math.degrees(angle))
    s.translate(V(0, 0, H_FRONT))
    return s


parts = {}
for side in (-1, 1):
    x_out = side * width / 2
    c = Part.makeCylinder(BTN_D / 2, BTN_DEPTH, V(x_out, side_y, btn_z), V(-side, 0, 0))
    parts["side button %s" % ("left" if side < 0 else "right")] = c
for name, fx in (("start button", -front_x), ("launch button", front_x)):
    parts[name] = Part.makeCylinder(BTN_D / 2, BTN_DEPTH, V(fx, 0, btn_z), V(0, 1, 0))
parts["display panel"] = under_top(panel_t + 1.0)

# Raspberry Pi 4 at the back, across the width: 85 x 56 board, ports up to ~16 mm high,
# on 5 mm standoffs. Power/HDMI edge faces forward and needs ~35 mm for the plugs.
pi_y1 = length - WALL
pi_y0 = pi_y1 - 56
pi_x0 = -width / 2 + WALL
parts["Pi 4"] = block(pi_x0, pi_x0 + 88, pi_y0, pi_y1, WALL + 5, WALL + 5 + 17)
parts["Pi 4 plugs"] = block(pi_x0, pi_x0 + 60, pi_y0 - 35, pi_y0, WALL + 5, WALL + 5 + 12)
parts["Pi 4 GPIO jumpers"] = block(pi_x0 + 7, pi_x0 + 58, pi_y1 - 6, pi_y1, WALL + 5, WALL + 5 + 26)
# Display driver board 66 x 58 on the floor in the middle, connectors up to ~12 mm.
parts["display board"] = block(-33, 33, 75, 133, WALL + 4, WALL + 4 + 13)

# Interior: housing minus walls (box approximation of the wedge).
outer = Part.Face(Part.makePolygon([V(-width / 2, 0, 0), V(-width / 2, length, 0), V(-width / 2, length, H_BACK),
                                    V(-width / 2, 0, H_FRONT), V(-width / 2, 0, 0)])).extrude(V(width, 0, 0))

print("housing %.0f x %.0f mm, %.0f-%.0f mm high; side buttons at %.0f mm from the front" %
      (width, length, H_FRONT, H_BACK, side_y))
names = list(parts)
problems = 0
for i, a in enumerate(names):
    for b in names[i + 1:]:
        if {a, b} == {"Pi 4", "Pi 4 GPIO jumpers"}:
            continue  # the jumpers sit on the Pi's header by design
        v = parts[a].common(parts[b]).Volume
        if v > 1:
            problems += 1
            print("  OVERLAP %-18s x %-18s %7.0f mm3" % (a, b, v))
for n, s in parts.items():
    outside = s.cut(outer).Volume
    if n.endswith("button"):
        continue  # buttons poke through the wall by design
    if outside > 1:
        problems += 1
        print("  OUTSIDE housing: %-18s %7.0f mm3" % (n, outside))
print("no overlaps" if problems == 0 else "%d problem(s)" % problems)
