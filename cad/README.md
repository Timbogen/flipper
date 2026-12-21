# VOID cabinet

## ELECROW 10.1-inch cabinet · rear USB-C prototype

[Assembled view](preview/elecrow.png) · [Rear view](preview/elecrow-rear.png) · [Exploded view](preview/elecrow-exploded.png) · [FreeCAD generator](elecrow.py) · [Prototype STLs](stl/10.1/)

The 144 × 283 mm body rises from 60 mm to 90 mm including the feet. The Pi mounts to the
display with the USB ports toward the scoreboard. The four snap-in buttons
use 24.3 mm holes through the full 2.5 mm walls. From the player’s viewpoint,
Start is black on the front left and Launch is red on the front right.
Both side flippers are white. The front button centres are 88 mm apart,
each 44 mm from the seam and 30 mm above the table. The narrow end of
each front opening faces the seam and stays hidden under the button rim.
Remove the temporary support material inside the openings before fitting
the buttons.

### Bambu Studio projects

Use the X2D 0.4 mm nozzle profile and textured PEI plate. Check filament
mapping in Studio before starting each plate.

| Project | Plate 1 | Plate 2 |
|---|---|---|
| [Fit parts](print/VOID-X2D-frame-and-parts.3mf) | Frame, button coupon, rear bracket and four straps | — |
| [Shell](print/VOID-01-Centered.3mf) | Left with pins | Right with sockets |
| [Base](print/VOID-01-Base.3mf) | Front and joining strip | Rear |

The shell uses black PETG Matte on the main nozzle and white PETG Matte
on the auxiliary nozzle. Keep its prime tower enabled. Both base plates
print flat in black PETG Matte at 0.20 mm with three walls, no supports
and no tower. Allow about 2 h 36 min and 94 g for the complete base.

### Display and hardware

The [ELECROW drawing](https://drive.google.com/file/d/1DRmr3fNg974ak_QZ6RIqpHR3zdRCEvz0/view)
gives a 260.14 × 130.13 mm module and 232.848 × 108.864 mm lit area.
Viewed from the front with the scoreboard at the top, the measured glass
borders are about 9 mm left and 13 mm right. The glass centre moves 2 mm
right to centre the picture. The opening leaves 1 mm around the lit area.
The 2 mm recess includes a 0.4 mm compressed foam gasket behind a 1.6 mm
lip. The outer edge of the opening has a 1.5 mm chamfer at 45 degrees.

The drawing and rear photos inform the first mounting layout. Verify the
four outer M2.5 post centres and their depth from the glass before printing
the shell. The model assumes 16.93 mm depth and approximate transverse
positions. The two left straps use 216.01 mm post spacing along the panel,
the two right straps 196 mm. Each strap connects one post to an M3 insert
in an end rail. Check screw engagement against the actual threaded holes.

### Rear power socket

[Underside cable path](preview/elecrow-routing.png) · [Socket bracket](stl/10.1/socket_plate.stl)

Use the [HuaLiSiJi B0FSQ8WNML](https://www.amazon.de/dp/B0FSQ8WNML)
**90 Degree Angle, 0.3 m** variant. The fourth gallery image dimensions
the flange at 24 × 10.2 × 5 mm, the body at 13.4 mm wide and the flexible
section at 240 mm. Screw spacing is unspecified. The printed pocket
captures both flange ears without relying on the screw pattern.

1. Print one socket plate pocket up and dry-fit the flange first. The
   24.7 × 10.9 × 5.3 mm pocket allows 0.35 mm per side. Slip the cable
   through the 6.4 mm notch, then slide the bracket over the socket body.
2. With the display installed, centre the socket at 25.5 mm above the
   table behind the 18 × 11 mm rear opening. Check that the PSU plug seats
   through the 2.5 mm wall and that the flange stays captured.
3. Point the male elbow toward the front buttons. Loop the lead under
   the Pi toward the rear, keeping it clear of the HDMI adapter, GPIO
   wires, display cable and fan or heatsink. The routing image highlights
   the cable in gold. The minimum modelled bend radius is 16 mm.
4. Only after checking the fit, bond the bracket rim to the inner rear
   wall across the seam. Keep adhesive off the connector. Removing the
   extension later requires releasing the bracket.

The model assumes a 5 mm cable and approximate plug, strain relief and
electronics shapes. The nominal 1.43 mm HDMI clearance is sensitive to
these assumptions. Check the physical fit, cable flexibility and Pi
power stability with the display attached before final assembly.
Button wires and the display power cable are not part of this fit check.

### Edge treatment

The top and bottom outer contours have 1.3 mm chamfers around the
rounded corners. The display bevel remains 1.5 mm. There are smaller
chamfers on the rear port, button openings, underside, vents,
mounting plate, splice and retaining straps. Shell and floor joint
faces stay square for bonding.

### Physical fit review

The printed gauge fit the powered display with the active area visible.
All four straps aligned in the dry fit. The buttons latched in both the
2 mm and 2.5 mm sections of the coupon, so the shell keeps its full wall
thickness. The front holes still have a small bridge relief for sideways
printing. Check clip engagement again on the printed shell.

Keep the short display power lead inside the rear wall without loading
either plug. The separate rear power inlet
feeds the Pi and does not replace this lead.

### Lightweight display fit frame

Print one each of `fit_front` and `fit_rear` face down. The proof frame
uses the shell's opening, chamfer, 5 mm of wall and full-height insert
bosses. The offset locating pads and dovetails are only for the fit frame.
Run `python3 cad/fit_plate.py` after the FreeCAD generator to nest both
halves, the button coupon, USB-C bracket and four straps on one plate.
The combined STL is in `cad/build/plate/`.

With the bezel face down, put the half with projecting keys at the
button end and the half with sockets at the scoreboard end. Align the
seams flush on a flat surface and press the keys together vertically.
Tape across the joints without covering the gasket land. Use the same
0.4 mm compressed gasket allowance as the shell. The short straps go on
the player's left, which appears on the right when viewed from behind.
Check all four holes before tightening anything. Support the display
separately throughout. This frame is a gauge, not a carrying handle.
The flat print checks the nominal geometry but cannot predict warping
of the full side-printed cabinet or verify wiring and cable clearances.

### Prototype assembly and print orientation

- Print two plates, one per side. Load `left.stl` and `left_white.stl`
  together as parts of one object, preserving their common origin. Repeat
  for `right`. Use black PETG Matte for the shell and all support material,
  white PETG Matte for the flush 0.6 mm inlay. The ringed O is based on
  the title artwork in `game/display.h`. The divider, 01 and tick marks
  follow the original cabinet concept. The white STL is an inlay, not a
  separate print. The white parts include START or LAUNCH and the arrow.
  Rotate the right assembly 180° on the plate after importing both STLs
  so LAUNCH clears the X2D auxiliary nozzle exclusion zone. The labeled
  3MF already includes this rotation. Keep supports on black PETG.
  The feet extend farther along the front to accommodate the labels.
- The exterior faces the bed and the joints face up. The footprint is about
  251.8 × 251.2 mm at 41°. The left half is 77 mm tall including the pins,
  the right 72 mm. Remove support material before assembly.
- Dry-fit the empty shell on a flat table. Slide the halves straight
  together, engaging both ends at once. The left has four 3 mm pins with
  tapered tips. The front sockets are 3.4 mm round. The rear slots allow
  an extra 0.5 mm each way along the cabinet length. Check that the feet
  sit flat, the bezel is flush and the rear socket plate seats correctly.
- Pull the halves apart, put a thin layer of PETG-compatible adhesive on
  the flat pads and end seams, and tape the halves together until cured.
  Leave the blind holes clear of adhesive. Keep the display out until
  cured. Fit the display before the buttons, rear bracket and base.
- Keep the glass parallel to the bezel. Guide it in from the open bottom
  until it is about 20 mm from seated. Shift it 2 mm toward the scoreboard
  to clear the front posts. As you close the last 20 mm, ease it back
  2 mm toward the front buttons, following the normal to the sloped bezel.
  Stop if it catches. Dry-fit this movement before bonding. Use two each
  of `strap_left` and `strap_right`. Check alignment without pulling
  the display into position with screws.
- Bond `front_base` and `rear_base` with `splice` across the inside joint.
  Centre the strip across the seam with 10 mm on each half. Keep the
  textured sides facing the table and dry-fit all four screw holes first.
  The vented base comes off as one piece. Four low-profile M3 screws go
  into the corner inserts. Keep the screw heads within the 4 mm floor recess.
  M3 insert pockets are 4 mm diameter × 6.5 mm deep throughout.

### Regenerate

Run from the repository root with FreeCAD, NumPy, Pillow and a C++17 compiler.
The generator exports the assembly as STEP and FCStd under `cad/build/10.1`.

```sh
freecadcmd "$PWD/cad/elecrow.py"
make -C game
./game/flipper --screenshot cad/build/void1540.bmp
python3 cad/studio.py cad/build/void1540.bmp cad/preview/elecrow.png
python3 cad/studio.py cad/build/void1540.bmp cad/preview/elecrow-rear.png --rear
python3 cad/studio.py cad/build/void1540.bmp cad/preview/elecrow-routing.png --routing
python3 cad/studio.py cad/build/void1540.bmp cad/preview/elecrow-exploded.png --exploded
```
