"""CPU product renders from assembled FreeCAD meshes. See cad/README.md."""
import argparse
import json
import math
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image, ImageFilter, ImageChops

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("variant", choices=["housing", "9.3", "10.4", "12.3"])
parser.add_argument("screen", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--exploded", action="store_true")
parser.add_argument("--draft", action="store_true")
args = parser.parse_args()
variant, exploded = args.variant, args.exploded
build = root / "build" / variant
width, length, front, back = map(float, (build / "size.txt").read_text().split())
triangles = []
petg, black, glass, ivory, steel, gold, green, screen = range(8)
up = (0,0,1)


def add(vertices, mat):
    points = np.asarray(vertices).reshape(-1, 9)
    triangles.append(np.column_stack((points, np.full(len(points), mat))))


def load(name, mat, lift=0):
    dtype = [('normal','<3f4'), ('points','<f4',(3,3)), ('attr','<u2')]
    mesh = np.fromfile(build/(name+".stl"), dtype=dtype, offset=84)
    add(mesh['points'] + [0,0,lift], mat)


def block(pos, size, mat, angle=0):
    c, s = math.cos(angle), math.sin(angle)
    pts = np.array([[x,y,z] for x in (-1,1) for y in (-1,1) for z in (-1,1)])*size/2
    pts = pts @ np.array([[1,0,0],[0,c,s],[0,-s,c]]) + pos
    faces = np.array([[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]])
    add(pts[faces[:,[0,1,2,0,2,3]]], mat)


def cylinder(pos, axis, radius, depth, mat, bevel=.12):
    axis = np.asarray(axis)
    tangent = np.roll(axis,1)
    t = np.linspace(0,2*math.pi,65)[:,None]
    radial = np.cos(t)*tangent + np.sin(t)*np.cross(axis,tangent)
    h = depth/2
    b = min(bevel,h*.99,radius*.99)
    profile = [(-h,0),(-h,radius-b)]
    for sign in (-1,1):
        for phi in np.linspace(0,math.pi/2,5)[::-sign]:
            profile.append((sign*(h-b+b*math.sin(phi)),radius-b+b*math.cos(phi)))
    profile += [(h,radius-b),(h,0)]
    rings = [pos+z*axis+r*radial for z,r in profile]
    for a,b in zip(rings,rings[1:]):
        add(np.stack([a[:-1],a[1:],b[1:],a[:-1],b[1:],b[:-1]],axis=1),mat)


def screw(x,y,z):
    sign = -1 if z<0 else 1
    cylinder((x,y,z-sign*4), up, 1.5, 8, steel)
    cylinder((x,y,z+sign), up, 2.8, 2, steel)
    cylinder((x,y,z+sign*2), up, 1.1, .1, black, 0)


def hardware(data):
    # Component models are illustrative, positioned from the FreeCAD fit model.
    shell_z = 448 if exploded else 0
    load("shell", petg, shell_z)
    load("floor", petg)
    for sign in (-1,1):
        for origin, axis in [((sign*width/2,*data["side"]),(sign,0,0)),
                             ((sign*data["front"][0],0,data["front"][1]),(0,-1,0))]:
            def button(offset, radius, depth, mat, bevel):
                pos = np.array(origin)+np.array(axis)*(offset+(66 if exploded else 0))
                pos[2] += shell_z
                cylinder(pos, axis, radius, depth, mat, bevel)
            button(1.5,15,3,ivory,.75)
            button(3,11.3,.5,black,.12)
            button(4.8,10.6,4.4,ivory,1.3)
            if exploded:
                button(-10,11.8,20,black,.4)
                button(-25,8,10,petg,.5)
                for terminal in (-4,4):
                    p = np.array(origin)+np.array(axis)*33
                    p[2] += shell_z+terminal
                    block(p,(6,3,.6) if axis[0] else (3,6,.6),gold)
    # Raspberry Pi 4 and its three ports facing the side cutout.
    x,y,z = data["pi"]
    z += 72 if exploded else 0
    block((x+42.5,y+28,z+.75),(85,56,1.5),green)
    for j in range(3):
        cy = y+9.5+18.5*j
        block((x+77.6,cy,z+9.5),(20,16,16),steel)
        for h in ([9.5] if not j else [6,13]):
            block((x+87.65,cy,z+h),(.2,13,11 if not j else 5.7),black)
            if j:
                block((x+87.8,cy,z+h+1),(.2,11,1.2),green if j==1 else petg)
    if not exploded:
        return
    for px in (3.5,61.5):
        for py in (3.5,52.5):
            cylinder((x+px,y+py,z+1.55),up,2.7,.1,gold,0)
            cylinder((x+px,y+py,z+1.61),up,1.4,.1,black,0)
    block((x+32.5,y+52.5,z+2.8),(51,5,2.6),black)
    for i in range(20):
        for row in (-1,1):
            block((x+32.5+(i-9.5)*2.54,y+52.5+row*1.27,z+7),(.6,.6,6),gold)
    for px,py,w in [(28,29,17),(46,28,12),(57,37,8)]:
        block((x+px,y+py,z+3),(w,w,3),black)
        for i in range(0,w,2):
            block((x+px+i-w/2+.5,y+py,z+7),(1,w,5),petg)
    for px in [11,26,40]:
        block((x+px,y+2,z+3),(9,6,3),steel)
    for px,py in [(11,18),(14,38),(46,10),(58,17),(28,43)]:
        block((x+px,y+py,z+2.5),(6,5,2),black)
        for i in range(4):
            block((x+px-3+i*2,y+py-4,z+2),(1,2,1),steel)
    load("GPIO clamp",petg,110)
    for name in ("clip A","clip B"):
        load(name,petg,108)
    for key,height in [("clamp",155),("clips",136),("feet",-17)]:
        for px,py in data[key]:
            screw(px,py,height)
    load("board plate",petg,195)
    angle = data["slope"]
    v0,w0 = data["driver"]
    def board(x,v,w,size,mat):
        pos = (x,v*math.cos(angle)-w*math.sin(angle),
               front+139+v*math.sin(angle)+w*math.cos(angle))
        block(pos,size,mat,angle)
    board(0,v0+36.5,w0-.8,(59,73,1.6),green)
    for v,w in [(16,10),(43,18)]:
        board(25,v0+v,w0-4,(10,w,5),steel)
    board(0,v0+68,w0+.6,(32,5,1.2),ivory)
    # Illustrative solder lands on the LCD-facing side of the driver.
    for i in range(24):
        board(-11.5+i,v0+64,w0+.04,(.48,2,.08),gold)
    for i in range(8):
        board(-22,v0+12+i*2.54,w0+.04,(1.6,1.6,.08),steel)
    for i in range(2):
        for j in range(5):
            board(19+3*i,v0+30+j*2,w0+.04,(1.5,1,.08),steel)
    for px,py in data["board"]:
        v = py*math.cos(angle)-w0*math.sin(angle)
        h = front+139+py*math.sin(angle)+w0*math.cos(angle)
        cylinder((px,v,h),up,2.4,.3,gold,0)
        cylinder((px,v,h+.2),up,1.5,.2,black,0)


if variant == "housing":
    hardware(json.loads((build/"assembly.json").read_text()))
    load("black",glass,286 if exploded else 0)
else:
    if exploded:
        raise ValueError("Only the printable housing has internal parts")
    load("body",petg)
    load("black",glass)
    load("caps",ivory)

load("screen",screen,286 if exploded else 0)
mesh = np.vstack(triangles).astype('f')
# Remove collapsed triangles at cylinder caps.
pts = mesh[:,:9].reshape(-1,3,3)
mesh = mesh[np.linalg.norm(np.cross(pts[:,1]-pts[:,0],pts[:,2]-pts[:,0]),axis=1)>1e-7]
frame = Image.open(args.screen).convert("L").resize((600,1600))
exe = root/"build"/"studio"
source = root/"studio.cpp"
if not exe.exists() or exe.stat().st_mtime < source.stat().st_mtime:
    subprocess.run(["c++","-std=c++17","-O3","-pthread",str(source),"-o",str(exe)],check=True)
w,h = (1600,2200) if exploded else (1920,1600)
if args.draft:
    w,h = w//3,h//3
cmd = [exe,str(w),str(h),str(len(mesh)),str(int(exploded)),str(2 if args.draft else 12)]
pixels = subprocess.run(cmd,input=mesh.tobytes()+frame.tobytes(),stdout=subprocess.PIPE,check=True)
raw = Image.frombytes("RGBA",(w,h),pixels.stdout)
shadow = raw.getchannel("A").filter(ImageFilter.GaussianBlur(w/680))
if exploded:
    # Let the floor shadow taper off inside the annotation margin.
    yy, xx = np.ogrid[:h,:w]
    edge = np.minimum(np.minimum(xx,w-1-xx),np.minimum(yy,h-1-yy))
    shadow = Image.fromarray((np.asarray(shadow)*np.minimum(1,edge/(w*.06))).astype("uint8"))
shade = shadow.point(lambda v: 255-.73*v).convert("RGB")
picture = ImageChops.multiply(raw.convert("RGB"),shade)
if exploded:
    from plate import annotate
    picture = annotate(picture)
picture.save(args.output)
