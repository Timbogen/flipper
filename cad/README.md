# VOID cabinet

[Assembled cabinet](preview/assembled.png) · [Exploded assembly](preview/exploded.png)

The printable design uses a 9.3-inch LCD. Its footprint is 101 × 240.9 mm,
with a 46 mm front and 78 mm back. The two front buttons start the game
and launch the ball. The side buttons operate the flippers.

The shell, floor, driver plate, clips and GPIO clamp come from the assembled
FreeCAD geometry. The driver plate remains provisional pending measurements
of the display and ribbon cable. The previews simplify the electronics,
switch bodies and hardware, and omit wiring and inserts. The exploded
spacing is for visibility. Use the STLs in `stl/` for printing.

## Regenerate the images

Run from the repository root with FreeCAD, Python 3, NumPy, Pillow,
Arial or DejaVu Sans, and a C++17 compiler. The CPU renderer compiles
`studio.cpp` into `cad/build/` on first use. On macOS, the FreeCAD app
bundles both `freecadcmd` and Python in `Contents/Resources/bin/`.

```sh
RENDER_ONLY=1 freecadcmd "$PWD/cad/housing.py"
python3 cad/studio.py housing docs/void.png cad/preview/assembled.png
python3 cad/studio.py housing docs/void.png cad/preview/exploded.png --exploded
```

The render-only option leaves the print STLs untouched. Add `--draft` to
either Python command for a quick layout check. The callouts in `plate.py`
are positioned for this cabinet and camera angle.

## Earlier concepts

These are solid mockups for comparing display sizes. Only the printable
housing above includes the internal mounting geometry.

[9.3 inches](preview/concept-9.3.png) · [10.4 inches](preview/concept-10.4.png) · [12.3 inches](preview/concept-12.3.png)

```sh
for size in 9.3 10.4 12.3; do
    VARIANT="$size" freecadcmd "$PWD/cad/housing_concept.py"
    python3 cad/studio.py "$size" docs/void.png "cad/preview/concept-$size.png"
done
```
