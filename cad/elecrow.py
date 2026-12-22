"""VOID 10.1 inch cabinet. Run with freecadcmd, see cad/README.md."""
import math
import sys
from pathlib import Path

import FreeCAD as App
import MeshPart
import Part

root = Path(__file__).resolve().parent
sys.path.insert(0, str(root))
from geometry import box, cyl, rounded_box, prism
from details import button_label, finish_shell, wordmark

V = App.Vector
build = root / 'build' / '10.1'
output = root / 'stl' / '10.1'
for folder in (build, output):
    folder.mkdir(parents=True, exist_ok=True)

# x positive to player's right, y from buttons to scoreboard. Panel coordinates
# (x,v,w) follow the slope, w=0 at the outer surface, negative below it.
W, L, front, rear = 144, 283, 58, 88
half, wall = W/2, 2.5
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


def print_part(name, part, side=0, logo=None, flip=False):
    part = part.removeSplitter()
    if not part.isValid() or len(part.Solids) != 1:
        raise ValueError(name)
    save(part, build / (name+'.stl'))
    pose = part.copy()
    if flip:
        pose.rotate(V(), V(1,0,0), 180)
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


def display_pads():
    """Locate the glass with 0.3 mm clearance on each side."""
    for side in (-1,1):
        edge = shift + side*(glass_w/2+.3)
        a,b = sorted((edge,side*70))
        for y in (-83,83):
            yield box(a,b,y-5,y+5,-4.5,-lip+.1)


# The shells print on their side walls and meet at the centre seam.
bottom = -2
outer = box(-half,half,0,L,bottom,100)
inner = rounded_box(-half+wall,half-wall,wall,L-wall,bottom-1,100,4.5)
shell = outer.common(slope(box(-100,100,-50,350,-150,0)))
# Match the upright corners to the top and bottom perimeter.
shell = shell.makeChamfer(1.3,shell.Edges)
envelope = shell
shell = shell.cut(inner.common(slope(box(-100,100,-50,350,-150,-lip))))
shell = shell.makeChamfer(.35,[e for e in shell.Edges if e.BoundBox.ZMax < bottom+.001
                               and abs(e.CenterOfMass.x-(half-wall)) < .001])
window = Part.makeLoft([opening(-3,1),opening(-chamfer,1),opening(1,2+chamfer)],True,True)
shell = shell.cut(slope(window))
pads, buttons = [], []

caps = {"flippers": [], "start": [], "launch": []}
# Post centres from ELECROW acrylic drawing. The upper and lower rows of the
# landscape rear drawing become the left and right columns in playing position.
post_columns = [(shift-30,216.01),(shift+26.4,196)]
for x, spacing in post_columns:
    for end in (-1,1):
        mount = mid + end*spacing/2
        pads.append(slope(cyl(3.25,(x,mount,-post_depth),(x,mount,-10))))

for sign in (-1,1):
    # The snap clips engaged through the full 2.5 mm wall on the fit coupon.
    shell = shell.cut(cyl(12.15,(sign*68,side_y,side_z),(sign*73,side_y,side_z)))
    fx = sign*front_x
    shell = shell.cut(cyl(12.15,(fx,-1,front_z),(fx,4,front_z)))
    # Include the 24 mm barrels through the walls in the assembly model.
    side_body = cyl(13.5,(sign*69,side_y,side_z),(sign*37,side_y,side_z))
    front_body = cyl(13.5,(fx,3,front_z),(fx,35,front_z))
    buttons += [side_body.fuse(cyl(12,(sign*72,side_y,side_z),(sign*68,side_y,side_z))),
                front_body.fuse(cyl(12,(fx,0,front_z),(fx,4,front_z)))]
    for a,b,r in [(0,3,15),(3,7,10.6)]:
        caps["flippers"].append(cyl(r,(sign*(half+a),side_y,side_z),(sign*(half+b),side_y,side_z)))
        caps["start" if sign < 0 else "launch"].append(cyl(r,(fx,-a,front_z),(fx,-b,front_z)))

for pad in display_pads():
    pad.translate(V(0,mid,0))
    shell = shell.fuse(slope(pad))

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
    # Tie the floor insert blocks into both adjacent walls.
    for y in (6.1,L-6.1):
        x = sign*63
        xa,xb = sorted((sign*58.5,sign*70))
        boss = box(xa,xb,y-3.7,y+3.7,5,15).common(envelope)
        boss = boss.cut(cyl(2,(x,y,4),(x,y,11.5)))
        shell = shell.fuse(boss)
        floor = floor.cut(cyl(1.7,(x,y,1),(x,y,6)))

for y in (87,158,214):
    for x in range(-48,49,8):
        floor = floor.cut(rounded_box(x-2,x+2,y,y+38,1,6,1.9))

# Locate both halves on the inside splice. Leave 1 mm of unbroken floor.
floor = bevel_faces(floor,.25,2,5)
splice = box(-54,54,125,145,5,8)
splice = splice.makeChamfer(.4,splice.Edges)
for y in (130,140):
    for x in (-44,44):
        pin = cyl(1.5,(x,y,3.8),(x,y,5.1))
        tip = Part.makeCone(1,1.5,.5,V(x,y,3.3))
        splice = splice.fuse(pin.fuse(tip))
        # Allow a little transverse shrinkage at the right pin.
        pin_pocket = cyl(1.7,(x,y,3),(x,y,6))
        if x > 0:
            pin_pocket = rounded_box(x-2.2,x+2.2,y-1.7,y+1.7,3,6,1.69)
        floor = floor.cut(pin_pocket)
splice = print_part("splice",splice,flip=True)
parts = {"socket_plate":plate}
shell = finish_shell(shell, half, L, front_x)
# End rails use local v measured inward from each end of the sloped lid.
# The two halves slide over the post ends before fitting the screw bridges.
def end_pose(item, rear_end):
    if rear_end:
        item = item.mirror(V(0,mid,0),V(0,1,0))
    return slope(item)


# Keep 0.25 mm free for sliding with a 0.4 mm gasket.
seat_z = -post_depth-.25


def screw_bridge(pitch, z):
    end = pitch/2+6
    bar = rounded_box(-end,end,21,30,z-5,z,1.8)
    for x in (-pitch/2,pitch/2):
        bar = bar.cut(cyl(1.75,(x,25.5,z-6),(x,25.5,z+1)))
    return bevel_faces(bar,.25,z-5,z)


# Keep the rear centre open while the shells slide over the short USB lead.
# Its return leg runs above the longer, recessed scoreboard bridge.
rail = box(-70,70,-4,11.45,seat_z-3,-lip+.1)
for x,spacing in post_columns:
    v = mid-spacing/2
    reach = v+4.5
    web = prism([(21,10),(70,10),(70,max(12,reach-36)),(33,reach),(21,reach)],
                'xy',seat_z-3,seat_z)
    if x < 0:
        web = web.mirror(V(),V(1,0,0))
    rail = rail.fuse(web).cut(cyl(1.6,(x,v,seat_z-4),(x,v,seat_z+1)))
for rear_end in (False,True):
    if rear_end:
        pitch, z = 52, -46
        support = rail.cut(box(-21,21,-5,12,-30,1))
        cheek = prism([(21,-4),(58,-4),(32,30.5),(21,30.5)],'xy',z,-13)
        support = support.fuse(cheek).fuse(cheek.mirror(V(),V(1,0,0)))
    else:
        pitch, z = 30, seat_z-3
        support = rail.fuse(prism([(-44,10),(-23.5,30.5),(23.5,30.5),(44,10)],'xy',z,-13))
    for x in (-pitch/2,pitch/2):
        support = support.cut(cyl(2,(x,25.5,z-1),(x,25.5,z+6.5)))
    support = end_pose(support,rear_end).common(envelope)
    if not rear_end:
        for x in (-front_x,front_x):
            support = support.cut(cyl(15.5,(x,-1,front_z),(x,46,front_z)))
    shell = shell.fuse(support)
    name = 'bridge_rear' if rear_end else 'bridge_front'
    bar = print_part(name,screw_bridge(pitch,z))
    parts[name] = end_pose(bar,rear_end)
    save(parts[name],build/(name+'.stl'))

# Side-wall shelves back up the middle edges without preloading the panel.
# Stop outside the HDMI adapter and keep the power plug accessible below.
for side in (-1,1):
    a,b = sorted((side*70,side*56))
    shelf = box(a,b,mid-16,mid+16,-16,-11)
    shelf = shelf.makeChamfer(.8,shelf.Edges)
    shell = shell.fuse(slope(shelf))

# Side-opening guides capture the original USB-C bracket when the case closes.
guide = box(16,25,L-14,L-2,10,34.6).cut(box(15,21.35,L-11.15,L,13.2,33.8))
guide = guide.fuse(prism([(24,L-14),(25,L-14),(38,L-2),(24,L-2)],'xy',10,34.6))
shell = shell.fuse(guide).fuse(guide.mirror(V(),V(1,0,0)))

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


# Continuous backing ribs between the lower and upper locating pins.
# Leave the rear socket bracket clear below the rear rib.
for rear_end,lo,hi in [(False,6,48),(True,35,78)]:
    depth = 7.55 if rear_end else 9
    rib = prism([(-15,2),(-8,depth),(8,depth),(15,2)],'xy',lo,hi)
    if rear_end:
        rib = rib.mirror(V(0,L/2,0),V(0,1,0))
    shell = shell.fuse(rib)

left = shell.common(box(-80,0,-1,300,bottom-1,100))
right = shell.common(box(0,80,-1,300,bottom-1,100))
# Trim 1 mm off the START-side block along the full post travel.
# Leave the screw bridge seat intact below the display post.
left = left.cut(slope(box(-26,1,29.5,31,seat_z,-12)))
for rear_end, heights in [(False,(13,42)), (True,(42,72))]:
    y = L-4.3 if rear_end else 5
    for z in heights:
        pin = cyl(2,(-.2,y,z),(6.3,y,z)).fuse(
            Part.makeCone(2,1.3,.7,V(6.3,y,z),V(1,0,0)))
        socket_cut = cyl(2.25,(-1,y,z),(7.6,y,z))
        if rear_end:
            socket_cut = box(-1,7.6,y-.5,y+.5,z-2.25,z+2.25)
            for offset in (-.5,.5):
                socket_cut = socket_cut.fuse(cyl(2.25,(-1,y+offset,z),(7.6,y+offset,z)))
        left = left.fuse(pin)
        right = right.cut(socket_cut)

# Use the same refined solids for the assembly, clearance checks and print.
parts['left'] = print_part('left',left,-1,logo=left_logo)
parts['right'] = print_part('right',right,1,logo=right_logo)

# Sliding keys at the ends of the seam. The waist at both faces captures
# vertical movement, while the 45 degree flanks print directly on the bed.
for x in (-61.5,61.5):
    pad = prism([(119,4),(123,8),(147,8),(151,4)],'yz',x-6.5,x+6.5)
    floor = floor.fuse(pad)
front_base = floor.common(box(-80,80,0,135,0,90))
rear_base = floor.common(box(-80,80,135,L,0,90))


def base_key(x, direction, clearance=0):
    w = 2.2 + clearance
    profile = [(x-w,2),(x+w,2),(x+w+2,4),(x+w+2,6),
               (x+w,8),(x-w,8),(x-w-2,6),(x-w-2,4)]
    return prism(profile,'xz',135-direction,135+direction*(10+2*clearance))


front_base = front_base.fuse(base_key(-61.5,1)).cut(base_key(61.5,-1,.35))
rear_base = rear_base.fuse(base_key(61.5,-1)).cut(base_key(-61.5,1,.35))
parts['front_base'] = print_part('front_base',front_base)
parts['rear_base'] = print_part('rear_base',rear_base)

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

# Estimated space for the short display USB cable, measured from the
# glass edge. Leave the lower outside corner free for the alignment rib.
edge = mid-glass_l/2
loop = prism([(edge,-11),(edge,-34),(edge+10,-44),(46,-44),(46,-11)],
             'yz',-19,18)
loop = loop.fuse(box(6,17,45,50,-18,-11)).fuse(box(-18,0,45,80,-42,-32))
loop = end_pose(loop,True)
for name in ('left','right','bridge_rear','socket_plate','socket','lead','posts'):
    fixed = parts[name] if name in parts else hardware[name]
    if loop.common(fixed).Volume > .01:
        raise ValueError(f'Display USB cable fouls {name}')

# Check separate buttons as well as fitted assemblies.
for i,button in enumerate(buttons):
    for other in buttons[:i]:
        if button.distToShape(other)[0] < 1:
            raise ValueError("Button bodies too close")
for name in ('bridge_front','bridge_rear','socket_plate'):
    hardware[name] = parts.pop(name)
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
