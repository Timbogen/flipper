# VOID — Deep Space Pinball

A three-ball, single-player pinball game for a 720 × 1540 portrait display.
The upper 120 pixels show score, balls including the current ball, sector,
multiplier, mission progress and a message line. The 710 × 1420 pixels below
are the table.

<img src="docs/void.png" width="240" alt="Center lane skill shot"> <img src="docs/multiball.png" width="240" alt="Three balls in play"> <img src="docs/raider.png" width="240" alt="Raider encounter">

## Tabletop cabinet

[10.1-inch cabinet preview](cad/preview/elecrow.png) · [Exploded view](cad/preview/elecrow-exploded.png) · [VOID 03 print files and assembly](cad/README.md)

<img src="cad/preview/elecrow.png" width="410" alt="VOID in the 10.1-inch tabletop cabinet"> <img src="cad/preview/elecrow-exploded.png" width="290" alt="Cabinet shell, display assembly, screw bridges and vented base">

## Website

[site/](site/index.html) is a static product page. It shows the cabinet from the
CAD meshes and runs `game/flipper.c` as WebAssembly on its screen. It loads
nothing from other servers. Preview it with

```sh
python3 -m http.server 8123 --directory site
```

After changing the game, cabinet or screenshots, rebuild its files with
`python3 site/tools/build.py` (requirements are listed in the script).

## Play on desktop

Install SDL2, pkg-config, make and a C11 compiler. From the repository root run

```sh
make -C game
./game/flipper --sound
```

Press Enter to start. Hold Space to charge the plunger and release to shoot.
A full charge takes 0.9 seconds. Try half power for the middle lane skill shot
(2,500 points). Use the left and right arrows for the flippers. Each press
also shifts the lit lanes. X and N nudge the table. Three nudges within
2.5 seconds tilt the table and disable scoring and flippers until the drain.
Escape quits. See [Pi setup and button wiring](docs/software.md) for the cabinet.

## Ramp missions and ranks

[View Patrol in play](docs/patrol.png)

Shoot into the ramp mouths along the arrows. The two left entrances sit
side by side and share a divider up to the crossing. From left to right, the three shots are

- **Patrol** runs under the bridge to the rollover lanes. Hit four bumpers in 30 seconds.
- **Hairpin** crosses over Patrol and pays 5,000. After three hits the small
  bumpers soften. The closed pocket feeds the ball past the spinner
  into the left flipper lane. A ball knocked back up that lane plays the pocket
  again. At ground level, the left-pointing triangle below
  the targets marks a tunnel under this return that drains to the left outlane.
- **Intercept** follows the right orbit. Hit two side targets in 30 seconds.

Flashing markers show which shots count. A bright spiral means a ramp can
award its entry bonus and start a mission. A dim spiral still carries the
ball, but bonuses recharge only after that ball drops below the inlane switches.

Success earns 20,000 points before multipliers and lights another lamp around
the lower planet. Eight promotions take you from Cadet to Legend. Further
missions still pay the bonus. Riding another ramp during a mission keeps the
current objective and timer. The timer pauses
in the shooter lane, during tilt, and during the core and Raider encounters.

## Sector objectives

Each ball gets one six-second save starting when it clears the shooter lane.
Work on all three sector objectives in any order during the same ball.

An unsaved drain clears active assignments, sector objectives, the core timer,
IN locks, lanes, target banks, stars, letters and shields. This also applies
before an extra ball. A save or a drain with another ball still in play keeps
mission progress. Score, rank, sector and multiplier last for the game.

- Hit the bumpers six times.
- Hit three different side targets. Short bars mark unscanned targets.
- Roll through three unlit lanes. Shift the lights to keep a dark lane under the ball.

Each objective scores 5,000 and raises the multiplier by one. Completing a side
bank earns 5,000 and lighting all three lanes earns 10,000. Each also raises
the multiplier, up to 9× for the rest of the game.

Finish all three objectives to open the core. Shoot upward between the markers
on the black hole within 25 seconds to earn 50,000 times your multiplier and
advance a sector. The timer pauses in the shooter lane. A timeout restarts
the objectives in the same sector.

The jackpot brings in a Raider. Hit it three times from any direction to clear it
and restart the sector objectives. The first two hits pay 10,000 each and the last
pays 75,000 before your multiplier. An unsaved drain ends the encounter.
Open the core and score another jackpot to bring the Raider back.

The Raider recharges in 0.75 seconds and the IN scoop in 1.5 seconds.
Both show a filling bar while recharging.
When the bar disappears, the target can register another hit.

## Multiball

Aim for the IN scoop beside the upper left bumper. Enter from any direction to
light one of three lamps and return the ball above the lanes. The third hit
on the same ball releases three balls in sequence. While at least two
remain, shoot the scoop marked JP for 25,000, then 50,000, rising by 25,000
per hit up to 125,000 before multipliers. The launch save ends when
multiball starts. The VOID letters and any armed shield pause until only
one ball remains. Only the last drain costs a ball.

## Other shots

- Send the ball through both outside spinners within five seconds for a
  7,500-point combo and 12 seconds of bumper frenzy. Each bumper then pays
  1,500 instead of 100. Faster passes score more. The opposite lane shows 7500.
- Complete both side banks on one ball to earn one extra ball per game. It plays after
  your next unsaved drain, keeping the same ball number.
- Enter either long ramp for 2,000 points and ride through the
  spinner. The left ramp feeds the lanes past the crescent moon. The moon
  still counts toward the bumper mission. The right ramp follows the shooter
  wall and sends the ball through the star field.
- Collect the three stars above the lanes for 500 points each and a 15,000-point
  Star Sweep bonus. The stars reset after a sweep or an unsaved drain.
- Hit all four VOID letters in any order for 10,000 points and a shield.
  The shield returns one center drain, then resets the letters. Both outlanes
  bypass the shield. An unsaved drain clears both letters and shield.
- Each return through an inlane earns 500 points. A spinning paddle in the
  left return slows fast balls before they reach the flipper.

## Verify

```sh
make -C game test
./game/flipper --screenshot /tmp/void.bmp
```

## Licence

VOID is released under the [MIT licence](LICENSE). The website lists the
libraries and font it includes in [licenses.txt](site/licenses.txt). The SD card
image also contains Linux and other free software under their own licences. Each
release carries their licence texts and source code as separate downloads.
