"""Cabinet feet and white PETG inlays, dimensions in mm."""
import math
import FreeCAD as App
import Part
from geometry import box, cyl, prism

V = App.Vector


def finish_shell(shell, half, length, front_x):
    # The base starts at z=2. Leave 25 mm of rim at each corner.
    def gap(a, b):
        return [(a,-3),(a,-2),(a+4,2),(b-4,2),(b,-2),(b,-3)]

    shell = shell.cut(prism(gap(25,length-25), 'yz', -80,80))
    # Extend the front feet under the two labels, leaving the centre open.
    shell = shell.cut(prism(gap(13-front_x,front_x-13), 'xz', -1,10))
    shell = shell.cut(prism(gap(25-half,half-25), 'xz', length-10,length+1))

    return shell


def button_label(text, centre):
    # 0.6 mm strokes span three layers in the side-down printing pose.
    outlines = {
        'S': [(4,6),(0,6),(0,2.5),(3,2.5),(3,1),(0,1),(0,0),
              (4,0),(4,3.5),(1,3.5),(1,5),(4,5)],
        'T': [(0,6),(4,6),(4,5),(2.5,5),(2.5,0),(1.5,0),(1.5,5),(0,5)],
        'A': [(0,0),(0,5),(1,6),(3,6),(4,5),(4,0),(3,0),(3,2),(1,2),(1,0)],
        'R': [(0,0),(0,6),(4,6),(4,2.5),(3,2.5),(4,0),
              (2.9,0),(1.9,2.5),(1,2.5),(1,0)],
        'L': [(0,6),(1,6),(1,1),(4,1),(4,0),(0,0)],
        'U': [(0,6),(1,6),(1,1),(3,1),(3,6),(4,6),(4,0),(0,0)],
        'N': [(0,0),(0,6),(1,6),(3,2.5),(3,6),(4,6),(4,0),(3,0),(1,3.5),(1,0)],
        'C': [(4,6),(0,6),(0,0),(4,0),(4,1),(1,1),(1,5),(4,5)],
        'H': [(0,0),(0,6),(1,6),(1,3.5),(3,3.5),(3,6),
              (4,6),(4,0),(3,0),(3,2.5),(1,2.5),(1,0)]
    }
    shapes = [prism([(centre-1.3,4.5),(centre+1.3,4.5),(centre,6.2)],'xz',0,.8)]
    for n, ch in enumerate(text):
        x = centre + (n-(len(text)-1)/2)*3.6 - 1.2
        letter = prism([(x+.6*u,.2+.6*v) for u,v in outlines[ch]],'xz',0,.8)
        if ch in 'AR':
            letter = letter.cut(box(x+.6,x+1.8,-1,1,2 if ch=='A' else 2.3,3.2))
        shapes.append(letter)
    label = Part.makeCompound(shapes)
    label.translate(V(0,0,4))
    return label


def wordmark(half, centre):
    """Game logo from game/display.h with a printable 1.1 mm orbit."""
    scale = .195
    x = half - .6

    def point(u,v):
        return centre + (u-345)*scale, 45 - v*scale

    def disc(u,v,r):
        y,z = point(u,v)
        return cyl(r*scale,(x,y,z),(half,y,z))

    def stroke(points):
        return prism([point(u,v) for u,v in points], 'yz', x, half)

    def bar(a,b):
        u,v = a
        w,h = b
        k = 5/math.hypot(w-u,h-v)
        du,dv = (v-h)*k,(w-u)*k
        return stroke([(u+du,v+dv),(w+du,h+dv),(w-du,h-dv),(u-du,v-dv)])

    v = bar((117,-18),(147,18)).fuse(bar((147,18),(177,-18)))
    for u,h in [(117,-18),(147,18),(177,-18)]:
        v = v.fuse(disc(u,h,5))

    def orbit(d):
        # Elliptical orbit tilted in the same direction as the title art.
        pts = []
        for i in range(120):
            t = math.tau*i/120
            u = (58+d)*math.cos(t)
            pts.append((246+u,(8+d)*math.sin(t)-.4*u))
        return stroke(pts)

    o = disc(246,0,28).cut(disc(246,0,19)).fuse(orbit(2.9).cut(orbit(-2.9)))
    i = stroke([(325,-22),(336,-22),(336,22),(325,22)])

    def bowl(start,r):
        return stroke([(start,-r),(438,-r),(438,r),(start,r)]).fuse(disc(438,0,r))

    d = bowl(384,22).cut(bowl(395,13))
    # The original cabinet artwork includes a divider, 01 and a scale.
    def rect(l,r,t,b):
        return stroke([(l,t),(r,t),(r,b),(l,b)])

    divider = rect(490,495,-26,26)
    zero = rect(523,545,-17,17).cut(rect(529,539,-11,11))
    one = stroke([(556,-11),(563,-17),(569,-17),(569,11),(576,11),
                  (576,17),(555,17),(555,11),(563,11),(563,-10),(556,-5)])
    marks = [rect(u-2.5,u+2.5,53 if n%4==0 else 62,73)
             for n,u in enumerate(range(114,575,23))]
    return Part.makeCompound([letter.removeSplitter() for letter in (v,o,i,d)]
                             + [divider,zero,one] + marks)
