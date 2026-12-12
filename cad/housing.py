# Printable housing for the tabletop flipper.
#
#   freecadcmd cad/housing.py
#
# Writes print-ready STLs (already in print orientation) to cad/stl/ and
# render meshes (assembled) to cad/build/housing/. Also runs a fit check:
# the parts inside are modelled as simple blocks and every overlap is reported.
#
# Coordinates (assembled): x across (left -, right +), y from the front (0)
# to the back, z up from the table. "Flat" coordinates (u, v, w) are on the
# sloped top: u = x, v along the slope from the front edge, w perpendicular
# to it (0 = top surface, negative = inside).
#
# Part sizes come from data sheets (VIEWE UEDX60160093-HMD-H, Raspberry Pi 4
# mechanical drawing) and typical part sizes; marked "guess" where unmeasured.

import json
import math
import os

import FreeCAD as App
import MeshPart
import Part

V = App.Vector
HERE = os.path.dirname(os.path.abspath(__file__))
STL_DIR = os.path.join(HERE, "stl")
BUILD = os.path.join(HERE, "build", "housing")
for d in (STL_DIR, BUILD):
    os.makedirs(d, exist_ok=True)

# ---------------------------------------------------------------- dimensions
PANEL_L, PANEL_W, PANEL_T = 231.0, 89.0, 7.3       # display module outline
AA_L, AA_W = 221.18, 82.94                          # active (lit) area
AA_FROM_TOP = 2.85                                  # AA starts 2.85 mm from the end without the cable
MARGIN = 6.0                                        # housing rim around the panel
H_FRONT, H_BACK = 46.0, 78.0                        # top surface height at front and back
WALL, TOP_T = 2.5, 2.0
FOOT = 2.0                                          # walls reach 2 mm below the floor plate: the feet
FLOOR_T = 3.0
FLOOR_Z0 = FOOT                                     # floor plate bottom
FLOOR_Z1 = FOOT + FLOOR_T                           # floor plate top
R_OUT = 8.0
R_IN = R_OUT - WALL

W = PANEL_W + 2 * MARGIN                            # 101
S = PANEL_L + 2 * MARGIN                            # length along the slope
ANG = math.asin((H_BACK - H_FRONT) / S)
L = S * math.cos(ANG)                               # footprint length
SIN, COS = math.sin(ANG), math.cos(ANG)

IN_X = W / 2 - WALL                                 # inner wall face, |x|
PANEL_V0 = MARGIN                                   # panel front end (along the slope)
PANEL_V1 = MARGIN + PANEL_L                         # panel back end, where the cable leaves
PANEL_W0, PANEL_W1 = -TOP_T - PANEL_T, -TOP_T       # panel back and front faces

# Arcade buttons (24 mm snap-in, Sanwa OBSF-24 style)
BTN_R = 12.15                                       # 24.3 mm hole
BTN_WALL = 2.0                                      # wall thickness at the button (snap clips)
BTN_BODY_R, BTN_BODY_D = 13.5, 32.0                 # body + microswitch behind the wall (guess)
SIDE_BTN = (55.0, 24.0)                             # side buttons: y, z
FRONT_BTN = (22.0, 21.0)                            # front buttons: |x|, z

# Heat-set inserts M3 (STCRERAG): 4.0 mm hole, 6.5 mm deep
INS_R, INS_D = 2.0, 6.5
SCREW_R = 1.7

# Raspberry Pi 4: 85 x 56, holes 3.5 mm in from the header edge, 58 x 49 apart
PI_X1 = IN_X - 2.8                                  # PCB right edge (ports stick out ~2.6 mm)
PI_X0 = PI_X1 - 85.0
PI_YB = L - WALL - 12.0                             # header (back) edge
PI_YF = PI_YB - 56.0                                # power/HDMI (front) edge
PI_Z0 = FLOOR_Z1 + 5.0                              # PCB bottom on 5 mm standoffs
PI_Z1 = PI_Z0 + 1.5
PI_HOLES = [(PI_X0 + px, PI_YB - py) for px in (3.5, 61.5) for py in (3.5, 52.5)]


def pin_xy(n):
    """Centre of GPIO header pin n (1..40) in housing coordinates."""
    col = (n - 1) // 2
    px = 32.5 - 9.5 * 2.54 + col * 2.54
    py = 3.5 + (1.27 if n % 2 else -1.27)           # odd pins: inner row
    return PI_X0 + px, PI_YB - py


# Display driver board 73 x 59, holes 65.2 x 51.2; the panel cable is folded
# back under the panel. GUESS until the display arrives: cable ~43 mm.
BOARD_L, BOARD_W, BOARD_T = 73.0, 59.0, 8.8
BOARD_V1 = PANEL_V1 - 43.0                          # board edge with the cable connector
BOARD_V0 = BOARD_V1 - BOARD_L
PLATE_V0, PLATE_V1 = BOARD_V0 - 4.0, PANEL_V1 - 35.0
PLATE_T = 2.0
STANDOFF_H = 4.0


# ------------------------------------------------------------------ helpers
def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, p0, p1):
    p0, p1 = V(*p0), V(*p1)
    return Part.makeCylinder(r, (p1 - p0).Length, p0, p1 - p0)


def to_top(s):
    s = s.copy()
    s.rotate(V(0, 0, 0), V(1, 0, 0), math.degrees(ANG))
    s.translate(V(0, 0, H_FRONT))
    return s


def flat_box(u0, u1, v0, v1, w0, w1):
    return to_top(box(u0, u1, v0, v1, w0, w1))


def top_point(u, v, w):
    return V(u, v * COS - w * SIN, H_FRONT + v * SIN + w * COS)


def below_top(offset):
    """Everything more than `offset` below the sloped top surface."""
    return to_top(box(-500, 500, -1000, 1000, -1000, -offset))


def rounded_box(x0, x1, y0, y1, z0, z1, r):
    b = box(x0, x1, y0, y1, z0, z1)
    return b.makeFillet(r, [e for e in b.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.99])


def prism(points2d, plane, a0, a1):
    """Polygon in a plane ('xz' or 'yz'), extruded along the remaining axis from a0 to a1."""
    if plane == "yz":
        pts = [V(a0, p, q) for p, q in points2d]
        d = V(a1 - a0, 0, 0)
    else:
        pts = [V(p, a0, q) for p, q in points2d]
        d = V(0, a1 - a0, 0)
    return Part.Face(Part.makePolygon(pts + [pts[0]])).extrude(d)


def teardrop(axis, c, r, a0, a1, flat=14.0):
    """Horizontal round hole with a point towards -z (that is up while the shell prints
    upside down), cut flat at `flat` mm from the centre so it stays under the button bezel."""
    p, q = c
    k = r / math.sqrt(2)
    tip = r * math.sqrt(2) - flat
    trap = [(p - k, q - k), (p + k, q - k), (p + tip, q - flat), (p - tip, q - flat)]
    if axis == "x":
        hole = cyl(r, (a0, p, q), (a1, p, q))
        return hole.fuse(prism(trap, "yz", a0, a1))
    hole = cyl(r, (p, a0, q), (p, a1, q))
    return hole.fuse(prism(trap, "xz", a0, a1))


def export(shape, path):
    if os.getenv("RENDER_ONLY") and os.path.dirname(path) == STL_DIR:
        return
    mesh = MeshPart.meshFromShape(Shape=shape, LinearDeflection=0.03, AngularDeflection=0.15)
    mesh.write(path)


# -------------------------------------------------------------------- shell
outer = rounded_box(-W / 2, W / 2, 0, L, 0, 300, R_OUT).common(below_top(0))
inner = rounded_box(-IN_X, IN_X, WALL, L - WALL, -1, 300, R_IN).common(below_top(TOP_T))
shell = outer.cut(inner)

# Window over the lit area, chamfered on the outside
aa_v0 = PANEL_V0 + AA_FROM_TOP
win_u, win_v0, win_v1 = AA_W / 2 + 0.3, aa_v0 - 0.3, aa_v0 + AA_L + 0.3
ch = 0.8
w_in = Part.makePolygon([V(-win_u, win_v0, -TOP_T - 1), V(win_u, win_v0, -TOP_T - 1),
                         V(win_u, win_v1, -TOP_T - 1), V(-win_u, win_v1, -TOP_T - 1),
                         V(-win_u, win_v0, -TOP_T - 1)])
w_mid = Part.makePolygon([V(-win_u, win_v0, -ch), V(win_u, win_v0, -ch), V(win_u, win_v1, -ch),
                          V(-win_u, win_v1, -ch), V(-win_u, win_v0, -ch)])
w_out = Part.makePolygon([V(-win_u - ch - 0.5, win_v0 - ch - 0.5, 0.5), V(win_u + ch + 0.5, win_v0 - ch - 0.5, 0.5),
                          V(win_u + ch + 0.5, win_v1 + ch + 0.5, 0.5), V(-win_u - ch - 0.5, win_v1 + ch + 0.5, 0.5),
                          V(-win_u - ch - 0.5, win_v0 - ch - 0.5, 0.5)])
window = Part.makeLoft([w_in, w_mid], True).fuse(Part.makeLoft([w_mid, w_out], True))
shell = shell.cut(to_top(window))

# Snap hooks that hold the panel (and the board plate) against the top
HOOK_T, HOOK_CATCH, HOOK_LEN = 1.4, 1.3, 10.0
hook_u = PANEL_W / 2 + 0.25
hooks = []
plate_hook_v = (PLATE_V0 + 6.0, PLATE_V1 - 6.0)
for v_c, depth in [(30.0, PANEL_T), (88.0, PANEL_T)] + [(v, PANEL_T + PLATE_T) for v in plate_hook_v] + [(PANEL_V1 - 10.0, PANEL_T)]:
    for s in (-1, 1):
        w_catch = -(TOP_T + depth + 0.1)
        tongue = box(hook_u, hook_u + HOOK_T, v_c - HOOK_LEN / 2, v_c + HOOK_LEN / 2,
                     w_catch - 1.6, -TOP_T + 0.01)
        catch = Part.Face(Part.makePolygon([V(hook_u + 0.01, v_c - HOOK_LEN / 2, w_catch),
                                            V(hook_u - HOOK_CATCH, v_c - HOOK_LEN / 2, w_catch),
                                            V(hook_u + 0.01, v_c - HOOK_LEN / 2, w_catch - 1.5),
                                            V(hook_u + 0.01, v_c - HOOK_LEN / 2, w_catch)])).extrude(V(0, HOOK_LEN, 0))
        h = tongue.fuse(catch)
        if s < 0:
            h = h.mirror(V(0, 0, 0), V(1, 0, 0))
        hooks.append(to_top(h))
# End stops for the panel (leave the middle of the back end free for the cable)
for u0, u1 in ((-32, -12), (12, 32)):
    hooks.append(flat_box(u0, u1, PANEL_V0 - 1.6, PANEL_V0 - 0.25, -TOP_T - 4, -TOP_T + 0.01))
for u0, u1 in ((-42, -22), (22, 42)):
    hooks.append(flat_box(u0, u1, PANEL_V1 + 0.25, PANEL_V1 + 1.6, -TOP_T - 4, -TOP_T + 0.01))
shell = shell.fuse(hooks)

# Corner bosses for the floor screws: inserts from below, 45-degree tops so they print
BOSS_R = 4.5
boss_xy = [(sx * (IN_X - 4.0), y, sx, sy) for sx in (-1, 1)
           for y, sy in ((WALL + 4.0, -1), (L - WALL - 4.0, 1))]
for bx, by_, sx, sy in boss_xy:
    col = cyl(BOSS_R, (bx, by_, FLOOR_Z1), (bx, by_, FLOOR_Z1 + 40))
    # half-space z <= 0, tilted 45 degrees so it rises towards the corner
    hs = box(-100, 100, -100, 100, -200, 0)
    hs.rotate(V(0, 0, 0), V(-sy, sx, 0), -45)
    hs.translate(V(bx, by_, FLOOR_Z1 + 10.0 + BOSS_R))
    shell = shell.fuse(col.common(hs))
    shell = shell.cut(cyl(INS_R, (bx, by_, FLOOR_Z1 - 1), (bx, by_, FLOOR_Z1 + INS_D)))

# Feet: the walls stand on four corner segments; the gaps let air in under the floor
FOOT_LEN = 28.0
gap = box(-W, W, -10, L + 10, -1, FOOT)
for sx in (-1, 1):
    for y0 in (-10, L - FOOT_LEN):
        x0 = W / 2 - FOOT_LEN if sx > 0 else -W
        x1 = W if sx > 0 else -W / 2 + FOOT_LEN
        gap = gap.cut(box(x0, x1, y0, y0 + FOOT_LEN + 10, -2, FOOT + 1))
shell = shell.cut(gap)

# Button holes: wall thinned to BTN_WALL around each hole
by, bz = SIDE_BTN
for s in (-1, 1):
    shell = shell.cut(teardrop("x", (by, bz), BTN_R, s * (W / 2 + 1), s * (IN_X - 1)))
    shell = shell.cut(cyl(16.0, (s * (IN_X - 0.01), by, bz), (s * (W / 2 - BTN_WALL), by, bz)))
fx, fz = FRONT_BTN
for s in (-1, 1):
    shell = shell.cut(teardrop("y", (s * fx, fz), BTN_R, -1, WALL + 1))
    shell = shell.cut(cyl(16.0, (s * fx, WALL + 0.01, fz), (s * fx, BTN_WALL, fz)))

# Right wall: Pi USB and LAN ports. Open to the bottom (no 54 mm bridge while printing);
# a tab on the floor plate fills the slot below the ports.
USB_Y0, USB_Y1, USB_Z0, USB_Z1 = PI_YF + 1.0, PI_YF + 55.0, PI_Z1 - 1.0, PI_Z1 + 17.5
shell = shell.cut(box(IN_X - 1, W / 2 + 1, USB_Y0, USB_Y1, -1, USB_Z1))
# Back wall: power cable hole (the USB-C plug fits through) and vents above the Pi
pc_x, pc_z = -30.0, 36.0
power = cyl(4.5, (pc_x - 2.5, L - WALL - 1, pc_z), (pc_x - 2.5, L + 1, pc_z))
power = power.fuse(cyl(4.5, (pc_x + 2.5, L - WALL - 1, pc_z), (pc_x + 2.5, L + 1, pc_z)))
power = power.fuse(box(pc_x - 2.5, pc_x + 2.5, L - WALL - 1, L + 1, pc_z - 4.5, pc_z + 4.5))
shell = shell.cut(power)
for k in range(7):
    x = 2.0 + 6.0 * k
    shell = shell.cut(box(x, x + 3.0, L - WALL - 1, L + 1, 42.0, 56.0))
shell = shell.removeSplitter()

# -------------------------------------------------------------- floor plate
fl = rounded_box(-IN_X + 0.3, IN_X - 0.3, WALL + 0.3, L - WALL - 0.3, FLOOR_Z0, FLOOR_Z1, R_IN - 0.3)
for bx, by_, _, _ in boss_xy:
    fl = fl.cut(cyl(SCREW_R, (bx, by_, FLOOR_Z0 - 1), (bx, by_, FLOOR_Z1 + 1)))
    fl = fl.cut(cyl(3.3, (bx, by_, FLOOR_Z0 - 1), (bx, by_, FLOOR_Z0 + 1.5)))   # screw head
# Vent slots under the Pi
for k in range(8):
    x = -30.0 + 6.0 * k
    fl = fl.cut(box(x, x + 2.5, PI_YF + 10.0, PI_YB - 10.0, FLOOR_Z0 - 1, FLOOR_Z1 + 1))
# Pi standoffs with pegs through the mounting holes
for hx, hy in PI_HOLES:
    fl = fl.fuse(cyl(3.0, (hx, hy, FLOOR_Z1 - 0.01), (hx, hy, PI_Z0)))
    peg = cyl(1.2, (hx, hy, PI_Z0 - 0.01), (hx, hy, PI_Z1 + 1.2))
    peg = peg.fuse(Part.makeCone(1.2, 0.8, 0.6, V(hx, hy, PI_Z1 + 1.2)))
    fl = fl.fuse(peg)
# Posts with inserts: GPIO clamp (behind the Pi) and two hold-down clips (front corners)
CLAMP_Z = 29.2                                       # under side of the clamp bar
clamp_posts = [(PI_X0 + 5.0, PI_YB + 6.0), (PI_X0 + 58.0, PI_YB + 6.0)]
clip_posts = [(PI_X0 - 4.0, PI_YF + 3.5), (PI_X0 + 61.0, PI_YF - 4.5)]
for (px, py), top, r in [(p, CLAMP_Z, 4.0) for p in clamp_posts] + [(p, PI_Z1, 3.8) for p in clip_posts]:
    fl = fl.fuse(cyl(r, (px, py, FLOOR_Z1 - 0.01), (px, py, top)))
    fl = fl.cut(cyl(INS_R, (px, py, top - INS_D), (px, py, top + 1)))
fl = fl.fuse(box(IN_X - 0.5, W / 2, USB_Y0 + 0.2, USB_Y1 - 0.2, FLOOR_Z0, FLOOR_Z1))   # tab into the slot
fl = fl.fuse(box(IN_X + 0.2, W / 2, USB_Y0 + 0.2, USB_Y1 - 0.2, FLOOR_Z0, USB_Z0))    # fills the wall
fl = fl.removeSplitter()

# ---------------------------------------------------------- small printed parts
# GPIO clamp bar: presses the jumper plugs onto the header (wires bent forward under it)
cb_x0, cb_x1 = clamp_posts[0][0] - 5.0, clamp_posts[1][0] + 5.0
clamp = box(cb_x0, cb_x1, PI_YB - 7.0, PI_YB + 10.0, CLAMP_Z, CLAMP_Z + 4.0)
for px, py in clamp_posts:
    clamp = clamp.cut(cyl(SCREW_R, (px, py, CLAMP_Z - 1), (px, py, CLAMP_Z + 5)))
clamp = clamp.makeFillet(1.0, [e for e in clamp.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.99 and e.Length < 5])

# Hold-down clips for the Pi's front corners
clips = []
c0 = box(clip_posts[0][0] - 3.8, PI_X0 + 6.0, PI_YF + 0.5, PI_YF + 7.5, PI_Z1, PI_Z1 + 3.0)
c0 = c0.cut(cyl(SCREW_R, (clip_posts[0][0], clip_posts[0][1], PI_Z1 - 1), (clip_posts[0][0], clip_posts[0][1], PI_Z1 + 4)))
c1 = box(PI_X0 + 57.5, PI_X0 + 64.5, clip_posts[1][1] - 3.8, PI_YF + 6.0, PI_Z1, PI_Z1 + 3.0)
c1 = c1.cut(cyl(SCREW_R, (clip_posts[1][0], clip_posts[1][1], PI_Z1 - 1), (clip_posts[1][0], clip_posts[1][1], PI_Z1 + 4)))
clips = [c0, c1]

# Display board plate (PROVISIONAL: check against the real display before printing)
bp = box(-PANEL_W / 2 + 0.1, PANEL_W / 2 - 0.1, PLATE_V0, PLATE_V1, PANEL_W0 - PLATE_T, PANEL_W0)
bp = bp.cut(box(-17, 17, BOARD_V1 - 10.0, PLATE_V1 + 1, PANEL_W0 - PLATE_T - 1, PANEL_W0 + 1))   # cable + connector
board_holes = [(su * (BOARD_W / 2 - 3.9), v) for su in (-1, 1) for v in (BOARD_V0 + 3.9, BOARD_V1 - 3.9)]
for hu, hv in board_holes:
    w0 = PANEL_W0 - PLATE_T
    bp = bp.fuse(cyl(3.5, (hu, hv, w0 + 0.01), (hu, hv, w0 - STANDOFF_H)))
    bp = bp.cut(cyl(INS_R, (hu, hv, w0 - STANDOFF_H - 1), (hu, hv, w0 - STANDOFF_H + INS_D)))
for u0, u1 in ((-38, -24), (24, 38)):                 # lighten
    bp = bp.cut(box(u0, u1, PLATE_V0 + 14, PLATE_V1 - 14, PANEL_W0 - PLATE_T - 1, PANEL_W0 + 1))
board_plate = to_top(bp.removeSplitter())

# Button test piece: two holes, one in 2.0 mm and one in 2.5 mm wall
bt = box(0, 70, 0, 36, 0, 2.5)
bt = bt.cut(box(35, 71, -1, 37, 2.0, 3))
bt = bt.cut(cyl(BTN_R, (17.5, 18, -1), (17.5, 18, 4)))
bt = bt.cut(cyl(BTN_R, (52.5, 18, -1), (52.5, 18, 4)))
button_test = bt

# ------------------------------------------------------------ the parts inside (fit check)
inside = {}
for s in (-1, 1):
    inside["side button " + ("L" if s < 0 else "R")] = cyl(BTN_BODY_R, (s * IN_X, by, bz), (s * (IN_X - BTN_BODY_D), by, bz))
    inside["front button " + ("L" if s < 0 else "R")] = cyl(BTN_BODY_R, (s * fx, WALL, fz), (s * fx, WALL + BTN_BODY_D, fz))
inside["panel"] = flat_box(-PANEL_W / 2, PANEL_W / 2, PANEL_V0, PANEL_V1, PANEL_W0, PANEL_W1)
bw0 = PANEL_W0 - PLATE_T - STANDOFF_H
inside["display board"] = flat_box(-BOARD_W / 2, BOARD_W / 2, BOARD_V0, BOARD_V1, bw0 - BOARD_T, bw0)
port_w = bw0 - 1.0 - 2.8                              # HDMI socket centre
hdmi_v = BOARD_V1 - 30.5
usbc_v = BOARD_V1 - 57.5
inside["HDMI ribbon plug"] = flat_box(BOARD_W / 2, BOARD_W / 2 + 12.0, hdmi_v - 11, hdmi_v + 11, port_w - 6, port_w + 6)
inside["USB-C angled plug"] = flat_box(BOARD_W / 2, BOARD_W / 2 + 13.0, usbc_v - 6, usbc_v + 6, port_w - 12, port_w + 4)
inside["Pi PCB"] = box(PI_X0, PI_X1, PI_YF, PI_YB, PI_Z0, PI_Z1)
inside["Pi USB+LAN"] = box(PI_X1 - 20, PI_X1 + 2.6, PI_YF + 1.5, PI_YF + 54.5, PI_Z1, PI_Z1 + 16)
inside["Pi header"] = box(pin_xy(1)[0] - 1.3, pin_xy(40)[0] + 1.3, PI_YB - 6.0, PI_YB - 1.0, PI_Z1, PI_Z1 + 8.5)
# Button plugs on pins 31, 33, 35, 37 (GPIO 6, 13, 19, 26) and 39 (ground): one row of five
inside["plugs pins 31-39"] = box(pin_xy(31)[0] - 1.3, pin_xy(39)[0] + 1.3, pin_xy(31)[1] - 1.3, pin_xy(31)[1] + 1.3,
                                 PI_Z1 + 2.5, CLAMP_Z - 0.01)
inside["Pi USB-C plug"] = box(PI_X0 + 5.0, PI_X0 + 17.5, PI_YF - 30, PI_YF, PI_Z0 - 1, PI_Z1 + 6)
inside["Pi micro-HDMI plug"] = box(PI_X0 + 20.0, PI_X0 + 32.0, PI_YF - 12, PI_YF, PI_Z0 - 4, PI_Z1 + 9)
inside["Pi heatsinks"] = box(PI_X0 + 22, PI_X0 + 60, PI_YF + 14, PI_YB - 12, PI_Z1, PI_Z1 + 10)

printed = {"shell": shell, "floor": fl, "GPIO clamp": clamp, "clip A": clips[0], "clip B": clips[1],
           "board plate": board_plate}

allowed = {frozenset(p) for p in [
    ("Pi PCB", "Pi USB+LAN"), ("Pi PCB", "floor"), ("Pi header", "plugs pins 31-39"), ("Pi PCB", "Pi USB-C plug"), ("Pi PCB", "Pi micro-HDMI plug"),
    ("Pi PCB", "clip A"), ("Pi PCB", "clip B"), ("clip A", "floor"), ("clip B", "floor"),
    ("GPIO clamp", "floor"), ("board plate", "display board"),
    ("display board", "HDMI ribbon plug"), ("display board", "USB-C angled plug"),
    ("Pi heatsinks", "Pi PCB"),
]}

print("housing %.1f x %.1f mm, %.0f to %.0f mm high, slope %.1f deg" % (W, L, H_FRONT, H_BACK, math.degrees(ANG)))
everything = dict(inside, **printed)
names = list(everything)
problems = 0
for i, a in enumerate(names):
    for b in names[i + 1:]:
        if frozenset((a, b)) in allowed:
            continue
        v = everything[a].common(everything[b]).Volume
        if v > 0.5:
            problems += 1
            print("  OVERLAP %-20s x %-20s %8.1f mm3" % (a, b, v))
# Panel against the hooks: the hooks must touch the panel edges, not cut into it
cavity = rounded_box(-IN_X + 0.01, IN_X - 0.01, WALL + 0.01, L - WALL - 0.01, FLOOR_Z1, 300, R_IN).common(below_top(TOP_T))
for n, s in inside.items():
    if "button" in n:
        continue
    out = s.cut(cavity).Volume
    if out > 0.5:
        problems += 1
        print("  OUTSIDE the cavity: %-20s %8.1f mm3" % (n, out))
print("fit check: " + ("no problems" if problems == 0 else "%d problem(s)" % problems))

# Clearance report for the tight spots
def gap(a, b):
    return everything[a].distToShape(everything[b])[0]


for a, b in [("display board", "Pi USB+LAN"), ("display board", "plugs pins 31-39"), ("HDMI ribbon plug", "shell"),
             ("USB-C angled plug", "shell"), ("front button L", "panel"), ("side button L", "panel"),
             ("side button L", "front button L"), ("GPIO clamp", "display board"), ("Pi USB+LAN", "shell")]:
    print("  clearance %-18s - %-18s %5.1f mm" % (a, b, gap(a, b)))

# Printability: no part may exceed the build plate
for n, s in printed.items():
    bb = s.BoundBox
    print("  %-12s %6.1f x %6.1f x %6.1f mm, %5.1f cm3" % (n, bb.XLength, bb.YLength, bb.ZLength, s.Volume / 1000))
    assert s.isValid(), n


# -------------------------------------------------------------------- export
def print_pose(s, flip=False, tilt=0.0):
    s = s.copy()
    if tilt:
        s.rotate(V(0, 0, 0), V(1, 0, 0), tilt)
    if flip:
        s.rotate(V(0, 0, 0), V(0, 1, 0), 180)
    bb = s.BoundBox
    s.translate(V(-bb.Center.x, -bb.Center.y, -bb.ZMin))
    return s


# Shell: sloped top flat on the plate (best surface on the visible side)
export(print_pose(shell, flip=True, tilt=-math.degrees(ANG)), os.path.join(STL_DIR, "1_shell.stl"))
export(print_pose(fl), os.path.join(STL_DIR, "2_floor.stl"))
export(print_pose(clamp), os.path.join(STL_DIR, "3_gpio_clamp.stl"))
export(print_pose(Part.makeCompound([clips[0], clips[1].translated(V(0, -30, 0))])), os.path.join(STL_DIR, "4_pi_clips.stl"))
bp_flat = bp.copy()
export(print_pose(bp_flat, flip=True), os.path.join(STL_DIR, "5_board_plate_PROVISIONAL.stl"))
export(print_pose(button_test), os.path.join(STL_DIR, "0_button_test.stl"))
ps = print_pose(shell, flip=True, tilt=-math.degrees(ANG)).BoundBox
print("  shell as printed: %.1f x %.1f x %.1f mm" % (ps.XLength, ps.YLength, ps.ZLength))

# Separate assembly meshes retain the original coordinate frame, unlike
# the rotated and centered print files. Keep hardware datums with the model.
for name, shape in printed.items():
    export(shape, os.path.join(BUILD, name + ".stl"))
with open(os.path.join(BUILD, "assembly.json"), "w") as f:
    json.dump(dict(pi=[PI_X0, PI_YF, PI_Z0], slope=ANG, driver=[BOARD_V0, bw0],
                   side=SIDE_BTN, front=FRONT_BTN, feet=[p[:2] for p in boss_xy],
                   clamp=clamp_posts, clips=clip_posts, board=board_holes), f)

# Render meshes (assembled)
body = shell.fuse([fl])
export(body, os.path.join(BUILD, "body.stl"))
caps, black = [], []
for s in (-1, 1):
    caps.append(cyl(15.0, (s * W / 2, by, bz), (s * (W / 2 + 3), by, bz)))
    caps.append(cyl(10.5, (s * W / 2, by, bz), (s * (W / 2 + 7), by, bz)))
    caps.append(cyl(15.0, (s * fx, 0, fz), (s * fx, -3, fz)))
    caps.append(cyl(10.5, (s * fx, 0, fz), (s * fx, -7, fz)))
export(Part.makeCompound(caps), os.path.join(BUILD, "caps.stl"))
export(flat_box(-PANEL_W / 2, PANEL_W / 2, PANEL_V0, PANEL_V1, PANEL_W0, PANEL_W1 - 0.05), os.path.join(BUILD, "black.stl"))
export(flat_box(-AA_W / 2, AA_W / 2, aa_v0, aa_v0 + AA_L, PANEL_W1 - 0.04, PANEL_W1 - 0.02), os.path.join(BUILD, "screen.stl"))
with open(os.path.join(BUILD, "size.txt"), "w") as f:
    f.write("%.1f %.1f %.1f %.1f\n" % (W, L, H_FRONT, H_BACK))
print("done")
