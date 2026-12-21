"""Basic solids shared by the printable cabinets (millimetres)."""
import math

import FreeCAD as App
import Part

V = App.Vector


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, y0, z0))


def cyl(r, p0, p1):
    p0, p1 = V(*p0), V(*p1)
    return Part.makeCylinder(r, (p1 - p0).Length, p0, p1 - p0)


def rounded_box(x0, x1, y0, y1, z0, z1, r):
    b = box(x0, x1, y0, y1, z0, z1)
    return b.makeFillet(r, [e for e in b.Edges if abs(e.tangentAt(e.FirstParameter).z) > 0.99])


def prism(points2d, plane, a0, a1):
    """Polygon in a plane ('xy', 'xz' or 'yz'), extruded along the remaining axis from a0 to a1."""
    if plane == "xy":
        pts = [V(p, q, a0) for p, q in points2d]
        d = V(0, 0, a1 - a0)
    elif plane == "yz":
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
