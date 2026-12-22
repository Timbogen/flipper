"""CPU product renders from assembled FreeCAD meshes. See cad/README.md."""
import argparse
from pathlib import Path
import subprocess

import numpy as np
from PIL import Image, ImageFilter, ImageChops

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("screen", type=Path)
parser.add_argument("output", type=Path)
views = parser.add_mutually_exclusive_group()
views.add_argument("--exploded", action="store_true")
views.add_argument("--rear", action="store_true")
views.add_argument("--routing", action="store_true")
parser.add_argument("--draft", action="store_true")
views.add_argument("--assembly", choices=("open", "closed"))
args = parser.parse_args()
underside = args.routing or args.assembly
exploded = args.exploded
build = root / "build" / "10.1"
width, length, front, back = map(float, (build / "size.txt").read_text().split())
triangles = []
petg, black, glass, ivory, steel, gold, green, screen, red = range(9)


def add(vertices, mat):
    points = np.asarray(vertices).reshape(-1, 9)
    triangles.append(np.column_stack((points, np.full(len(points), mat))))


def load(name, mat, lift=0, offset=0):
    dtype = [('normal','<3f4'), ('points','<f4',(3,3)), ('attr','<u2')]
    mesh = np.fromfile(build/(name+".stl"), dtype=dtype, offset=84)
    add(mesh['points'] + [offset,0,lift], mat)


for name, sign in (("left",-1), ("right",1)):
    offset = sign*48 if args.assembly == "open" else 0
    load(name, petg, 270 if exploded else 0, offset)
    load(name+"_white", ivory, 270 if exploded else 0, offset)
if not underside:
    for name in ("front_base", "rear_base"):
        load(name, petg)
    load("splice", petg, 25 if exploded else 0)
load("socket_plate", steel if args.assembly else petg, 270 if exploded else 0)
load("socket", black, 270 if exploded else 0)
if not args.assembly:
    load("power", black, 134 if exploded else 0)
    if not exploded:
        load("lead", gold if args.routing else black)
    for name, material in (("flippers", ivory), ("start", black), ("launch", red)):
        load(name, material, 270 if exploded else 0)
    if exploded or args.routing:
        load("buttons", black, 270 if exploded else 0)
for name, material in [("glass", glass), ("driver", black), ("pi", green),
                       ("gpio", black), ("hdmi", steel), ("ports", steel), ("posts", ivory if args.assembly else steel)]:
    load(name, material, 134 if exploded else 0)
load("screen", screen, 134 if exploded else 0)
if not args.assembly:
    load("foam", black, 189 if exploded else 0)
if args.assembly == "open":
    load("bridge_rear", gold, offset=-48)
else:
    for name in ("bridge_front", "bridge_rear"):
        load(name, gold if underside else petg, 52 if exploded else 0)

mesh = np.vstack(triangles).astype('f')
# Remove collapsed triangles at cylinder caps.
pts = mesh[:,:9].reshape(-1,3,3)
if underside:
    # Turn the open cabinet over, keeping the scoreboard at the top.
    pts[:,:,0] *= -1
    pts[:,:,2] = back-pts[:,:,2]
mesh = mesh[np.linalg.norm(np.cross(pts[:,1]-pts[:,0],pts[:,2]-pts[:,0]),axis=1)>1e-7]
frame = Image.open(args.screen).convert("L").resize((600,1600))
exe = root/"build"/"studio"
source = root/"studio.cpp"
if not exe.exists() or exe.stat().st_mtime < source.stat().st_mtime:
    subprocess.run(["c++","-std=c++17","-O3","-pthread",str(source),"-o",str(exe)],check=True)
w,h = (1600,2200) if exploded else (1920,1600)
if args.draft:
    w,h = w//3,h//3
cmd = [exe,str(w),str(h),str(len(mesh)),str(3 if underside else 2 if args.rear else int(exploded)),str(2 if args.draft else 12)]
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
picture.save(args.output)
