"""Regenerate site/assets from the CAD meshes, the game source and docs/.

Needs zig, node, npm, cwebp, NumPy and fontTools. Run cad/elecrow.py first so
cad/build/10.1 exists. Usage: python3 site/tools/build.py [game font model shots vendor]
"""
import json
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
tools, assets = root / "site/tools", root / "site/assets"
tmp = Path(tempfile.mkdtemp())
source = (root / "game/flipper.c").read_text()


def game():
    (tmp / "game.inc").write_text(source[:source.index("// Headless modes")])
    subprocess.run(["zig", "cc", "--target=wasm32-wasi", "-mexec-model=reactor", "-O2", "-std=gnu11",
                    "-I", tools / "stub", "-I", root / "game", "-I", tmp, "-Wl,--gc-sections", "-s",
                    tools / "web.c", "-lm", "-o", assets / "void.wasm"], check=True)
    (assets / "void.wasm").chmod(0o644)


def font():
    """The game's own 3x5 glyphs as a web font."""
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    block = source[source.index("static const char *glyph"):source.index("return NULL")]
    bits = re.findall(r'"([01]{15})"', block)
    glyphs = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-!", bits))
    # Punctuation the site needs and the game does not have.
    glyphs.update({".": "000000000000010", ",": "000000000010100", ":": "000010000010000",
                   "/": "001001010100100", "?": "110001010000010", "'": "010010000000000",
                   "+": "000010111010000", "€": "011110100110011"})
    cell = 160
    names, cmap, shapes, widths = [".notdef", "space"], {32: "space"}, {}, {}
    for name in names:
        shapes[name] = TTGlyphPen(None).glyph()
        widths[name] = (cell * 3, 0)
    for ch, rows in glyphs.items():
        name = "u%04X" % ord(ch)
        pen = TTGlyphPen(None)
        for j in range(5):
            for i in range(3):
                if rows[j * 3 + i] == "1":
                    x, y = i * cell, (4 - j) * cell
                    pen.moveTo((x, y))
                    for p in ((x, y + cell), (x + cell, y + cell), (x + cell, y)):
                        pen.lineTo(p)
                    pen.closePath()
        names.append(name)
        shapes[name], widths[name] = pen.glyph(), (cell * 4, 0)
        cmap[ord(ch)] = name
        if ch.isalpha():
            cmap[ord(ch.lower())] = name
    fb = FontBuilder(1000, isTTF=True)
    fb.setupGlyphOrder(names)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(shapes)
    fb.setupHorizontalMetrics(widths)
    fb.setupHorizontalHeader(ascent=880, descent=-120)
    fb.setupOS2(sTypoAscender=880, sTypoDescender=-120, usWinAscent=880, usWinDescent=120)
    fb.setupNameTable({"familyName": "VOID Pixel", "styleName": "Regular"})
    fb.setupPost()
    fb.font.flavor = "woff"
    fb.save(assets / "void.woff")


def model():
    import numpy as np
    folder = root / "cad/build/10.1"
    dtype = [("n", "<f4", 3), ("p", "<f4", (3, 3)), ("a", "<u2")]
    parts = {}
    for name in ("left right left_white right_white front_base rear_base splice bridge_front bridge_rear "
                 "socket_plate socket glass driver pi gpio hdmi ports posts buttons power lead "
                 "flippers start launch").split():
        parts[name] = np.fromfile(folder / (name + ".stl"), dtype=dtype, offset=84)["p"].astype("f8")

    # Each cap is a rim plus a plunger. Separate the plunger so it can move.
    def split(name, axis, centre):
        tri = parts.pop(name)
        other = [a for a in range(3) if a != axis]
        r = np.hypot(*(tri[:, :, a] - c for a, c in zip(other, centre)))
        # Both cylinders share one axis. Triangles follow solid by solid.
        half = len(tri) // 2
        rim, cap = (tri[:half], tri[half:]) if r[:half].max() > r[half:].max() else (tri[half:], tri[:half])
        assert r[:half].max() != r[half:].max(), name
        return rim, cap

    both = parts.pop("flippers")
    for side, sign in (("left", -1), ("right", 1)):
        key = "flip_" + side
        parts[key] = both[both[:, :, 0].mean(1) * sign > 0]
        parts[key + "_rim"], parts[key + "_cap"] = split(key, 0, (66, 27))
    for key, x in (("start", -44), ("launch", 44)):
        parts[key + "_rim"], parts[key + "_cap"] = split(key, 1, (x, 28))

    blob, views, accessors, meshes, nodes = b"", [], [], [], []

    def accessor(data, kind, ctype, target, **extra):
        nonlocal blob
        views.append(dict(buffer=0, byteOffset=len(blob), byteLength=data.nbytes, target=target))
        blob += data.tobytes()
        accessors.append(dict(bufferView=len(views) - 1, componentType=ctype, count=len(data), type=kind, **extra))
        return len(accessors) - 1

    for name, tri in parts.items():
        cross = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
        area = np.linalg.norm(cross, axis=1)
        tri, cross, area = tri[area > 1e-7], cross[area > 1e-7], area[area > 1e-7]
        face = cross / area[:, None]
        corners = tri.reshape(-1, 3)
        owner = np.repeat(np.arange(len(tri)), 3)
        _, where = np.unique(np.round(corners, 3), axis=0, return_inverse=True)
        where = where.ravel()
        order = np.argsort(where, kind="stable")
        normals = np.empty_like(corners)
        # Smooth across curves, keep edges sharper than 32 degrees.
        for group in np.split(order, np.flatnonzero(np.diff(where[order])) + 1):
            n, w = face[owner[group]], area[owner[group]]
            close = (n @ n.T > np.cos(np.radians(32))) * w
            s = close @ n
            normals[group] = s / np.linalg.norm(s, axis=1, keepdims=True)
        # CAD is x right, y towards the scoreboard, z up. glTF is y up.
        def turn(v):
            return np.stack((v[:, 0], v[:, 2], -v[:, 1]), 1)
        full = np.round(np.hstack((turn(corners), turn(normals))), 4).astype("<f4")
        unique, index = np.unique(full, axis=0, return_inverse=True)
        pos, nor = unique[:, :3].copy(), unique[:, 3:].copy()
        a = accessor(pos, "VEC3", 5126, 34962, min=pos.min(0).tolist(), max=pos.max(0).tolist())
        b = accessor(nor, "VEC3", 5126, 34962)
        c = accessor(index.ravel().astype("<u4"), "SCALAR", 5125, 34963)
        meshes.append(dict(name=name, primitives=[dict(attributes=dict(POSITION=a, NORMAL=b), indices=c)]))
        nodes.append(dict(name=name, mesh=len(meshes) - 1))
    doc = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes,
               meshes=meshes, accessors=accessors, bufferViews=views, buffers=[dict(byteLength=len(blob))])
    text = json.dumps(doc).encode()
    text += b" " * (-len(text) % 4)
    raw = tmp / "raw.glb"
    raw.write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob))
                    + struct.pack("<I4s", len(text), b"JSON") + text
                    + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    subprocess.run(["npx", "--yes", "@gltf-transform/cli@4", "optimize", raw, assets / "void.glb",
                    "--compress", "meshopt", "--simplify-error", "0.0002", "--join", "false",
                    "--flatten", "false", "--instance", "false", "--palette", "false"], check=True)


def shots():
    """Square crops of the real screenshots, kept lossless for hard pixels."""
    for name, y in (("patrol", 420), ("multiball", 470), ("raider", 640)):
        subprocess.run(["cwebp", "-quiet", "-lossless", "-crop", "0", str(y), "720", "720",
                        root / f"docs/{name}.png", "-o", assets / f"{name}.webp"], check=True)



def vendor():
    """three.js and the text font, served from the site instead of a CDN."""
    packages = tmp / "vendor"
    packages.mkdir()
    (packages / "package.json").write_text("{}")
    subprocess.run(["npm", "install", "--silent", "--ignore-scripts", "three@0.187.0",
                    "@fontsource-variable/instrument-sans@5.2.8"], cwd=packages, check=True)
    used = sorted(set(re.findall(r"THREE\.(\w+)", (root / "site/main.js").read_text())))
    (packages / "entry.js").write_text(
        "export { %s } from 'three';\n" % ", ".join(used)
        + "export { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';\n"
        + "export { MeshoptDecoder } from 'three/addons/libs/meshopt_decoder.module.js';\n")
    subprocess.run(["npx", "--yes", "esbuild@0.25", "entry.js", "--bundle", "--minify", "--format=esm",
                    "--legal-comments=inline", "--outfile=" + str(assets / "three.js")], cwd=packages, check=True)
    fonts = packages / "node_modules/@fontsource-variable/instrument-sans"
    (assets / "instrument-sans.woff2").write_bytes(
        (fonts / "files/instrument-sans-latin-wght-normal.woff2").read_bytes())

    zig = Path(re.search(r'lib_dir\W+"([^"]+)"', subprocess.run(
        ["zig", "env"], capture_output=True, text=True, check=True).stdout)[1])
    libc = zig / "libc/wasi"
    notices = [
        ("VOID: game, cabinet, artwork and website", root / "LICENSE"),
        ("three.js (assets/three.js)", packages / "node_modules/three/LICENSE"),
        ("Instrument Sans (assets/instrument-sans.woff2)", fonts / "LICENSE"),
        ("wasi-libc (in assets/void.wasm)", libc / "LICENSE-MIT"),
        ("cloudlibc, part of wasi-libc (in assets/void.wasm)", libc / "libc-bottom-half/cloudlibc/LICENSE"),
        ("musl, part of wasi-libc (in assets/void.wasm)", libc / "libc-top-half/musl/COPYRIGHT"),
    ]
    mit = (root / "LICENSE").read_text().split("\n\n", 2)[2]
    text = "".join("%s\n%s\n\n%s\n\n\n" % (name, "=" * len(name), path.read_text().strip()) for name, path in notices)
    for name, owner in (("meshoptimizer decoder (in assets/three.js)", "Copyright (c) 2016-2026 Arseny Kapoulkine"),
                        ("Zig runtime (in assets/void.wasm)", "Copyright (c) Zig contributors")):
        text += "%s\n%s\n\nMIT License\n\n%s\n\n%s\n\n" % (name, "=" * len(name), owner, mit)
    (root / "site/licenses.txt").write_text(text)


for step in sys.argv[1:] or ["game", "font", "model", "shots", "vendor"]:
    {"game": game, "font": font, "model": model, "shots": shots, "vendor": vendor}[step]()
