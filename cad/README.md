# VOID 03 · Side-entry prototype

[Open](preview/void-03-open.png) · [Closed](preview/void-03-closed.png) · [Shell halves](print/VOID-03-Webbed.3mf) · [Base and two bridges](print/VOID-03-Base-and-Bridges.3mf)

[Assembled](preview/elecrow.png) · [Rear](preview/elecrow-rear.png) · [Exploded](preview/elecrow-exploded.png) · [Cable routing](preview/elecrow-routing.png)

The 144 × 283 mm cabinet rises from 60 mm to 90 mm including the feet.
Slide the side shells over the display posts and screw the bridges across
the seam. The USB-C bracket slides into guides in the rear wall.
Only the base joining strip needs glue.

## Print projects

Use the X2D 0.4 mm nozzle profile and textured PEI plate. Check filament
mapping in Studio before starting each plate.

| Project | Plate 1 | Plate 2 | Total PETG |
|---|---|---|---|
| [Reinforced shell](print/VOID-03-Webbed.3mf) | Left with pins, 4 h 09 min | Right with sockets, 4 h 14 min | 268 g |
| [Base and bridges](print/VOID-03-Base-and-Bridges.3mf) | Front and pinned strip, 1 h 23 min | Rear and two bridges, 1 h 32 min | 100 g |

The [USB-C bracket](print/VOID-03-USB-C-Bracket.3mf) is a separate 16 min,
4 g plate in black PETG Matte, printed with the pocket facing up. The base
parts print flat in black PETG Matte, pins up, with three walls and no
supports. The shell uses black PETG Matte on the main nozzle for the body and
supports, and white PETG Matte on the auxiliary nozzle for the inlay. Keep the
prime tower enabled. [Left alone](print/VOID-03-Left.3mf) is the same left half
with fewer supports in the screw holes (4 h 03 min, 130 g).

If importing [individual STLs](stl/10.1/), load each shell and its matching
white inlay as parts of the same object with their shared origin. Both
shells print exterior down, seam up. Rotate the right assembly 180° on
the plate to clear the auxiliary nozzle exclusion zone. The 3MF includes
this rotation.

## Display and buttons

The [ELECROW drawing](https://drive.google.com/file/d/1DRmr3fNg974ak_QZ6RIqpHR3zdRCEvz0/view)
gives a 260.14 × 130.13 mm module and 232.848 × 108.864 mm lit area.
Viewed from the front with the scoreboard at the top, the measured glass
borders are about 9 mm left and 13 mm right. The glass centre moves 2 mm
right to centre the picture. The opening leaves 1 mm around the lit area.
The bezel has a 1.6 mm lip and integral pads with 0.3 mm nominal side
clearance. The M2.5 post spacing along the display is 216.01 mm on the
player’s left and 196 mm on the right. Mount the Pi on the display’s
standoffs with the USB ports toward the scoreboard.

The two 32 mm side shelves sit 9 mm behind the glass face, leaving
1 mm clearance for the assumed 8 mm panel thickness. Check that the
shelves clear the backplate, ribbon and HDMI adapter. The four mounting
posts carry the display.

The START-side block has a 1 mm relief for the post to slide past.
If all four holes are slightly offset, shift the display about 0.37 mm
toward the scoreboard to match the post positions in the drawing.
Start all four M2.5 screws by hand before tightening any of them.

Use white 24 mm snap-in flippers, black START on the front left and red
LAUNCH on the front right. The four round bores are 24.3 mm in diameter
through 2.5 mm walls. Clear the support material before fitting the buttons.

## Rear power socket

Use the [HuaLiSiJi B0FSQ8WNML](https://www.amazon.de/dp/B0FSQ8WNML)
**90 Degree Angle, 0.3 m** variant. The fourth gallery image dimensions
the flange at 24 × 10.2 × 5 mm, the body at 13.4 mm wide and the flexible
section at 240 mm. Screw spacing is unspecified. The printed pocket
captures both flange ears without relying on the screw pattern.

Dry-fit the flange first. The 24.7 × 10.9 × 5.3 mm pocket allows 0.35 mm per side. Slip the cable
through the 6.4 mm notch, then slide the bracket over the socket body.

Keep the bracket unglued. After assembly, point the male elbow toward
the buttons and loop the lead under the Pi. Keep it clear of the HDMI
adapter, GPIO and cooling hardware. Check that the plug seats fully.
The short USB lead from the Pi powers the display. The rear supports
leave a 42 mm central opening. Keep the loop inside the scoreboard edge
and between the display and the long bridge. Turn it back toward the Pi
before the lower alignment rib. The CAD reserves space for the bend and
both plugs based on photos. Check the real cable without forcing it.

## Assembly

In the open and closed views above the scoreboard is at the top. The four
light dots are the display posts. Gold identifies the black PETG bridges.

1. Clear the support material, especially under the four mounting seats and in the two USB-C bracket guides. Install the four M3 bridge inserts and four base inserts. The nominal pockets are 4 mm diameter by 6.5 mm deep. Check your actual inserts and screw engagement.
2. Trial-fit the empty shell, pins and bridges first. The halves should meet by hand. The two 5 mm thick bridges take two M3 screws each. M3 × 10 mm gives nominally 5 mm of thread engagement. Check that the screws cannot bottom out. Separate the halves. Loosely attach the **64 mm rear bridge** to the left shell with one screw as shown in the open view. Leave the 42 mm front bridge off.
3. Support the screen face down on a clean padded support within the display opening. Leave the edges free for the bezel to pass beneath. Keep the buttons and base off. Keep the display horizontal, with the Pi facing up. Protect the glass. Connect the short display USB cable and tuck the loop into the space described above.
4. Slide each half inward from its own side. Guide the rear USB-C bracket with its cable into both channels as the halves close. Keep the panel extension unplugged from the Pi until the halves meet. Guide the free end of the long bridge onto the opposite seat. Check that the display lead passes between the bridge and the display. Each seat passes over a threaded post. Confirm all four holes line up. Stop if anything catches.
5. Check the fit before tightening. The glass-to-post depth is 16.93 mm. The distance from bezel underside to seat is 17.58 mm, leaving 0.65 mm total for the gasket and sliding clearance. With a 0.4 mm gasket there is nominally 0.25 mm travel. Do not clamp the glass or use the screws to pull misaligned halves shut.
6. With the cover off, fit the second rear bridge screw and install the short front bridge. Check the cable is free, then snug the four bridge screws. Secure the display through the four 3 mm thick seats with the M2.5 post screws. Confirm thread depth, post contact and an even reveal around the lit area. Fit the buttons, route the wiring and verify USB-C retention.
7. Lay the two base halves textured side down. Slide the keys together horizontally. Dry-fit the pinned strip and corner screws before bonding the strip across the seam on the inside. Keep that adhesive off the shell. Once cured, screw the cover to all four corners with M3 × 8 mm screws; M3 × 10 mm bottoms out here. For disassembly, remove the cover, disconnect the wiring as needed, remove the display screws, the front bridge and the right rear bridge screw, then slide the shells apart.

The CAD check covers sideways travel past simplified display, post, Pi, HDMI and bracket shapes and straight access to the upper screws. Foam friction, print tolerances, flex, actual wiring and long-term strength still need a physical check.

## Regenerate VOID 03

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
python3 cad/studio.py cad/build/void1540.bmp cad/preview/void-03-open.png --assembly open
python3 cad/studio.py cad/build/void1540.bmp cad/preview/void-03-closed.png --assembly closed
```
