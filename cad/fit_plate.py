"""Nest the two display frame halves around the six small fit parts in mm."""
from pathlib import Path
import struct

root = Path(__file__).resolve().parent
models = root / 'stl' / '10.1'
plate = root / 'build' / 'plate'
plate.mkdir(parents=True, exist_ok=True)
layout = [
    ('fit_front', -13, -25),
    ('fit_rear', 13, 29),
    ('button_test', 0, 46),
    ('socket_plate', 0, 9),
    ('strap_left', -24, -37), ('strap_left', -8, -37),
    ('strap_right', 8, -37), ('strap_right', 24, -37),
]

triangle = struct.Struct('<12fH')
mesh = bytearray()
for name, x, y in layout:
    data = (models / (name+'.stl')).read_bytes()
    for face in triangle.iter_unpack(data[84:]):
        p = list(face)
        for i in (3,6,9):
            p[i] += x
            p[i+1] += y
            if abs(p[i+2]) < 1e-6:
                p[i+2] = 0
        mesh.extend(triangle.pack(*p))

header = struct.pack('<80sI', b'VOID - 8 fit parts, mm', len(mesh)//triangle.size)
(plate / 'VOID-X2D-frame-and-parts.stl').write_bytes(header + mesh)
