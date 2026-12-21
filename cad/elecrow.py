"""VOID 10.1 inch cabinet. Run with freecadcmd, see cad/README.md."""
import math
import sys
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root))
from geometry import box, cyl, rounded_box, teardrop, prism
from details import button_label, finish_shell, wordmark

V = App.Vector
build = root / 'build' / '10.1'
output = root / 'stl' / '10.1'
for folder in (build, output):
    folder.mkdir(parents=True, exist_ok=True)

# x positive to player's right, y from buttons to scoreboard. Panel coordinates
# (x,v,w) follow the slope, w=0 at the outer surface, negative below it.
W, L, front, rear = 144, 283, 58, 88
half, wall, radius = W/2, 2.5, 7
angle = math.atan2(rear-front, L)
mid = math.hypot(L, rear-front)/2
glass_w, glass_l, shift = 130.13, 260.14, 2
lit_w, lit_l = 108.864, 232.848
recess, gasket, chamfer = 2, .4, 1.5
lip = recess-gasket
post_depth = recess+16.93
side_y, side_z, front_x, front_z = 66, 27, 44, 28


def slope(part):
    part = part.copy()
    part.rotate(V(), V(1,0,0), math.degrees(angle))
    part.translate(V(0,0,front))
    return part


def panel_rect(w, l, bottom, top, x=0):
    return box(x-w/2, x+w/2, mid-l/2, mid+l/2, bottom, top)


def opening(z, margin):
    a, b = lit_w/2+margin, lit_l/2+margin
    return Part.makePolygon([V(x,mid+y,z) for x,y in
                             [(-a,-b),(a,-b),(a,b),(-a,b),(-a,-b)]])


def bevel_faces(part, amount, *levels):
    """Chamfer the perimeter and holes on selected horizontal faces."""
    edges = [e for e in part.Edges if e.BoundBox.ZLength < 1e-5 and
             any(abs(e.CenterOfMass.z-z) < 1e-5 for z in levels)]
    return part.makeChamfer(amount,edges)


def rear_pose(part):
    # Local XY is the socket face. Z runs into the cabinet.
    part = part.copy()
    part.rotate(V(), V(1,0,0), 90)
    part.translate(V(0,L,23.5))
    return part


def save(part, path):
    mesh = MeshPart.meshFromShape(Shape=part, LinearDeflection=.03, AngularDeflection=.15)
    mesh.write(str(path))


def print_part(name, part, side=0, logo=None):
    part = part.removeSplitter()
    if not part.isValid() or len(part.Solids) != 1:
        raise ValueError(name)
    save(part, build / (name+'.stl'))
    pose = part.copy()
    if side:
        pose.rotate(V(), V(0,1,0), side*90)
        pose.rotate(V(), V(0,0,1), -side*41)
    bb = pose.optimalBoundingBox()
    offset = V(-bb.Center.x,-bb.Center.y,-bb.ZMin)
    pose.translate(offset)
    if logo is not None:
        inlay = logo.copy()
        inlay.rotate(V(), V(0,1,0), side*90)
        inlay.rotate(V(), V(0,0,1), -side*41)
        inlay.translate(offset)
        save(inlay, output/(name+'_white.stl'))
    print('%s: %.2f x %.2f x %.2f mm' % (name,bb.XLength,bb.YLength,bb.ZLength))
    if max(bb.XLength,bb.YLength) > 256 or bb.ZLength > 260:
        raise ValueError('Outside X2D build volume')
    save(pose, output / (name+'.stl'))
    return part


def display_fit_frame(body):
    """Two face-down U sections, with full-height bosses and shallow walls."""
    frame = body.copy()
    frame.translate(V(0,0,-front))
    frame.rotate(V(),V(1,0,0),-math.degrees(angle))
    frame.translate(V(0,-mid,0))
    frame = frame.common(box(-80,80,-150,150,-5,1))
    # Keep the actual four bosses, without carrying the full wall height.
    for x in (shift-30,shift+26.4):
        for end in (-1,1):
            v = end*(mid-8.1)
            frame = frame.fuse(body_boss(x,v))
    # Short registration pads on the test piece locate the offset glass.
    for side in (-1,1):
        edge = shift + side*(glass_w/2+.3)
        for y in (-83,83):
            a,b = sorted((edge,side*70))
            frame = frame.fuse(box(a,b,y-5,y+5,-4.5,-lip+.1))
    def keys(clearance):
        tabs = []
        for x in (-62.5,62.5):
            neck, tip = 2.45+clearance,4.25+clearance
            points = [V(x+u,y,-3) for u,y in [(-neck,-1),(neck,-1),
                      (tip,8+clearance),(-tip,8+clearance)]]
            tabs.append(Part.Face(Part.makePolygon(points+[points[0]])).extrude(V(0,0,4)))
        return Part.makeCompound(tabs)

    front_mask = box(-80,80,-150,0,-25,2)
    for name, mask in [('fit_front',front_mask.fuse(keys(0))),
                       ('fit_rear',front_mask.fuse(keys(.2)))]:
        piece = frame.common(mask) if name=='fit_front' else frame.cut(mask)
        piece.rotate(V(),V(0,1,0),180)
        print_part(name,piece)


def body_boss(x,v):
    boss = cyl(3.55,(x,v,-post_depth),(x,v,-lip+.1))
    return boss.cut(cyl(2,(x,v,-post_depth-1),(x,v,-post_depth+6.5)))


# Open bottom. The two shells print on the side walls and bond at the centre.
bottom = -2
outer = rounded_box(-half,half,0,L,bottom,100,radius)
inner = rounded_box(-half+wall,half-wall,wall,L-wall,bottom-1,100,radius-wall)
shell = outer.common(slope(box(-100,100,-50,350,-150,0)))
# Bevel both complete outer contours, including the rounded corners.
shell = shell.makeChamfer(1.3,[e for e in shell.Edges if e.BoundBox.ZLength < 2])
shell = shell.cut(inner.common(slope(box(-100,100,-50,350,-150,-lip))))
shell = shell.makeChamfer(.35,[e for e in shell.Edges if e.BoundBox.ZMax < bottom+.001
                               and abs(e.CenterOfMass.x-(half-wall)) < .001])
window = Part.makeLoft([opening(-3,1),opening(-chamfer,1),opening(1,2+chamfer)],True,True)
shell = shell.cut(slope(window))
pads, buttons, straps = [], [], []
caps = {"flippers": [], "start": [], "launch": []}
# Retainers join M2.5 module posts to M3 inserts in the end rails.
# Post centres from ELECROW acrylic drawing. The upper and lower rows of the
# landscape rear drawing become the left and right columns in playing position.
for sign, x, spacing in [(-1,shift-30.0,216.01),(1,shift+26.4,196)]:
    for end in (-1,1):
        mount = mid + end*spacing/2
        anchor = mid + end*(mid-8.1)
        shell = shell.fuse(slope(body_boss(x,anchor)))
        lo, hi = sorted((mount,anchor))
        strap = rounded_box(x-4,x+4,lo-3,hi+3,0,3,2.7)
        for v,r in [(mount,1.45),(anchor,1.7)]:
            strap = strap.cut(cyl(r,(x,v,-1),(x,v,4)))
        strap = bevel_faces(strap,.25,0,3)
        if end == -1:
            print_part('strap_'+('left' if sign<0 else 'right'),strap)
        strap.translate(V(0,0,-post_depth-3))
        straps.append(slope(strap))
        pads.append(slope(cyl(3.25,(x,mount,-post_depth),(x,mount,-10))))
    # The snap clips engaged through the full 2.5 mm wall on the fit coupon.
    shell = shell.cut(cyl(12.15,(sign*68,side_y,side_z),(sign*73,side_y,side_z)))
    # Relief points toward the seam (+print Z) on horizontal front openings.
    fx = sign*front_x
    hole = teardrop('y',(sign*front_z,front_x),12.15,-1,4)
    hole.rotate(V(),V(0,1,0),sign*90)
    hole.translate(V(0,0,2*front_z))
    shell = shell.cut(hole)
    # Include the 24 mm barrels through the walls in the assembly model.
    side_body = cyl(13.5,(sign*69,side_y,side_z),(sign*37,side_y,side_z))
    front_body = cyl(13.5,(fx,3,front_z),(fx,35,front_z))
    buttons += [side_body.fuse(cyl(12,(sign*72,side_y,side_z),(sign*68,side_y,side_z))),
                front_body.fuse(cyl(12,(fx,0,front_z),(fx,4,front_z)))]
    for a,b,r in [(0,3,15),(3,7,10.6)]:
        caps["flippers"].append(cyl(r,(sign*(half+a),side_y,side_z),(sign*(half+b),side_y,side_z)))
        caps["start" if sign < 0 else "launch"].append(cyl(r,(fx,-a,front_z),(fx,-b,front_z)))

display_fit_frame(shell)

# Reproduce the two wall thicknesses on the button fit coupon.
coupon = box(0,70,0,36,0,2.5).cut(box(35,71,-1,37,2,3))
for x in (17.5,52.5):
    coupon = coupon.cut(cyl(12.15,(x,18,-1),(x,18,4)))
print_part("button_test",coupon)

# Ease only the entry to the snap holes, retaining the cylindrical grip.
rims = []
for edge in shell.Edges:
    bb = edge.BoundBox
    if bb.ZMin < 7 or bb.ZMax > 43:
        continue
    if (bb.YMax < .001 and abs(edge.CenterOfMass.x) < 61 or
        bb.XLength < .001 and abs(abs(bb.XMin)-half) < .001):
        rims.append(edge)
shell = shell.makeChamfer(.35,rims)

# HuaLiSiJi B0FSQ8WNML, 90 degree 0.3 m. Capture the flange instead of
# relying on the undocumented screw pitch. Print the pocket facing up.
flange_w, flange_h, flange_t = 24, 10.2, 5
slop = .35
passage = rounded_box(-9,9,-5.5,5.5,-1,wall+1,3)
shell = shell.cut(rear_pose(passage))
shell = shell.makeChamfer(.8,[e for e in shell.Edges if e.BoundBox.YMin > L-.001
                               and abs(e.CenterOfMass.x)<10 and 16<e.CenterOfMass.z<31])
depth = flange_t + .3 + 3
plate = rounded_box(-21,21,-10,10,0,depth,3)
pw, ph = flange_w/2+slop, flange_h/2+slop
plate = plate.cut(box(-pw,pw,-ph,ph,3,depth+1))
plate = plate.cut(box(-7.3,7.3,-ph,ph,-1,depth+1))
# Feed the cable sideways through the notch, then seat the socket.
plate = plate.cut(box(-3.2,3.2,ph-.1,11,-1,depth+1))
plate = bevel_faces(plate,.3,0,depth)
print_part("socket_plate",plate)
plate.rotate(V(),V(1,0,0),180)
plate.translate(V(0,0,wall+depth))
plate = rear_pose(plate)
save(plate,build/"socket_plate.stl")
seat = wall
socket = rounded_box(-12,12,-5.1,5.1,seat,seat+flange_t,4.9)
socket = socket.fuse(rounded_box(-6.7,6.7,-5.1,5.1,seat+4,seat+35,2))
socket = socket.cut(rounded_box(-4.6,4.6,-1.8,1.8,seat-1,seat+8,1.7))
socket = rear_pose(socket)

floor = rounded_box(-69.2,69.2,2.8,L-2.8,2,5,4.2)
for sign in (-1,1):
    # Corner pillars stay outside the panel insertion path.
    for y in (6.1,L-6.1):
        x = sign*63
        boss = cyl(3.8,(x,y,5),(x,y,15))
        boss = boss.cut(cyl(2,(x,y,4),(x,y,11.5)))
        shell = shell.fuse(boss)
        floor = floor.cut(cyl(1.7,(x,y,1),(x,y,6)))
for y in (87,158,214):
    for x in range(-48,49,8):
        floor = floor.cut(rounded_box(x-2,x+2,y,y+38,1,6,1.9))

# Bond the base halves using a flat splice on the interior.
floor = bevel_faces(floor,.25,2,5)
splice = box(-54,54,125,145,5,8)
splice = splice.makeChamfer(.4,splice.Edges)
print_part("splice",splice)
parts = {"socket_plate":plate}
shell = finish_shell(shell, half, L, front_x)
logo_y = L-77
right_logo = wordmark(half, logo_y)
left_logo = right_logo.copy()
left_logo.rotate(V(0,logo_y,0),V(0,0,1),180)
left_logo = Part.makeCompound([left_logo, button_label('START',-front_x)])
right_logo = Part.makeCompound([right_logo, button_label('LAUNCH',front_x)])
for name, logo in [('left_white',left_logo),('right_white',right_logo)]:
    shell = shell.cut(logo)
    save(logo,build/(name+'.stl'))
    parts[name] = logo


def alignment_joint(rear_end):
    # Both halves print seam up. Ramp the inner pads at 45 degrees so
    # their glue faces and the upward-facing sockets need no support.
    pad = prism([(-14,2),(-7.5,8.5),(7.5,8.5),(14,2)], 'xy', -4,4)
    pin = cyl(1.5,(-.2,5,0),(4.4,5,0)).fuse(
        Part.makeCone(1.5,.9,.6,V(4.4,5,0),V(1,0,0)))
    # Locate on the front pins. Let the rear pair float along the length
    # to accommodate a small difference in shrinkage between prints.
    socket = cyl(1.7,(-1,5,0),(5.6,5,0))
    if rear_end:
        socket = socket.fuse(box(-1,5.6,4.5,5.5,-1.7,1.7))
        for y in (4.5,5.5):
            socket = socket.fuse(cyl(1.7,(-1,y,0),(5.6,y,0)))
    return pad, pin, socket.removeSplitter()


left = shell.common(box(-80,0,-1,300,bottom-1,100))
right = shell.common(box(0,80,-1,300,bottom-1,100))
for rear_end, heights in [(False,(13,36)), (True,(42,66))]:
    pad, pin, socket_cut = alignment_joint(rear_end)
    for z in heights:
        def place(shape):
            item = shape.copy()
            if rear_end:
                item = item.mirror(V(),V(0,1,0))
            item.translate(V(0,L if rear_end else 0,z))
            return item

        block = place(pad)
        left = left.fuse(block.common(box(-20,0,-1,L+1,0,100))).fuse(place(pin))
        right = right.fuse(block.common(box(0,20,-1,L+1,0,100))).cut(place(socket_cut))

# Use the same refined solids for the assembly, clearance checks and print.
parts['left'] = print_part('left',left,-1,logo=left_logo)
parts['right'] = print_part('right',right,1,logo=right_logo)
for name,a,b in [('front_base',0,135),('rear_base',135,L)]:
    parts[name] = floor.common(box(-80,80,a,b,0,10))
    print_part(name,parts[name])

parts["splice"] = splice

# Simplified occupied volumes, not fabrication drawings of the electronics.
glass = slope(panel_rect(glass_w,glass_l,-10,-recess,shift))
screen = slope(panel_rect(lit_w,lit_l,-recess,-recess+.02))
foam = slope(panel_rect(115,239,-recess,-lip).cut(panel_rect(112,236,-3,0)))
driver = slope(box(-54,18,mid-65,mid+95,-14,-10))
pi = slope(box(-42,14,mid-26,mid+59,-29,-27))
ports = slope(box(-41,13,mid+42,mid+61,-45,-29))
gpio = slope(box(7,14,mid-23,mid+30,-51,-29))
hdmi = slope(box(-54,-42,mid-6,mid+11,-32,-14))
# Reverse the USB-C plug to exit toward the buttons, away from HDMI.
# The male end measures 25 mm including its tip. Overmould and lead OD
# are estimates. The first U bends down underneath the Pi.
usb_c = box(-60,-42,122,137,31,39)
usb_c = usb_c.fuse(cyl(2.8,(-57,118,35),(-57,123,35)))
wire = 2.5
level = 17.5


def bend(x,y,r,start,angle,z=level):
    arc = Part.makeTorus(r,wire,V(x,y,z),V(0,0,1),0,360,angle)
    arc.rotate(V(x,y,0),V(0,0,1),start)
    return arc


def segment(x,y,u,v):
    return cyl(wire,(x,y,level),(u,v,level))


tilt = math.asin((35-level)/40)
cx = -57+20*math.cos(tilt)
exit_x = 2*cx+57
centre = V(cx,118,(35+level)/2)
lead = bend(cx,118,20,180,180,centre.z)
lead.rotate(centre,V(0,1,0),math.degrees(tilt))
# S bends use the remaining length behind the GPIO plugs.
far = 32.13
lead = lead.fuse([
    segment(exit_x,118,exit_x,160),
    bend(exit_x+25.5,160,25.5,90,90),
    segment(exit_x+25.5,185.5,far-25.5,185.5),
    bend(far-25.5,211,25.5,-90,90),
    bend(far-16,211,16,0,90),
    segment(far-16,227,16,227),
    bend(16,243,16,180,90),
    segment(0,243,0,L-seat-35)])
# Keep the entire cable path fixed relative to the raised display and Pi.
for item in (usb_c,lead):
    item.translate(V(0,0,6))
print("Cable path %.2f mm, HDMI gap %.2f mm, solids %d" % (
    lead.Volume/(math.pi*wire**2), hdmi.distToShape(usb_c.fuse(lead))[0],len(lead.Solids)))
hardware = dict(glass=glass,driver=driver,pi=pi,ports=ports,gpio=gpio,power=usb_c,hdmi=hdmi,
                socket=socket,lead=lead,posts=Part.makeCompound(pads),buttons=Part.makeCompound(buttons))
hardware['straps'] = Part.makeCompound(straps)
# Check separate buttons as well as fitted assemblies.
for i,button in enumerate(buttons):
    for other in buttons[:i]:
        if button.distToShape(other)[0] < 1:
            raise ValueError("Button bodies too close")
for name, item in hardware.items():
    for other, fixed in {**parts,**hardware}.items():
        if other == name or (other in hardware and other < name):
            continue
        if item.BoundBox.intersect(fixed.BoundBox):
            overlap = item.common(fixed).Volume
            if overlap > .01:
                raise ValueError(f'OVERLAP {name} {other} {overlap:.2f} mm3')
assembly = dict(hardware,screen=screen,foam=foam)
for name, shapes in caps.items():
    assembly[name] = Part.makeCompound(shapes)
for name,item in assembly.items():
    save(item,build/(name+'.stl'))
(build/'size.txt').write_text(f'{W} {L} {front} {rear}\n')
doc = App.newDocument('VOID')
for name,item in {**parts,**assembly}.items():
    doc.addObject('Part::Feature',name).Shape = item
doc.recompute()
doc.saveAs(str(build/'VOID.FCStd'))
Part.export(doc.Objects,str(build/'VOID.step'))
print('Assembly exported')
