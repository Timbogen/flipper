# Shopping list

Prices are rough estimates (December 2026), not checked against the live pages.
Amazon links were found by web search; check the listing before ordering.

## Already owned

- Raspberry Pi 4 B with a 2.5 A USB-C power supply, microSD card, heatsinks (the Pi 3 stays as a spare)
- M3 screws (the Pi 4 needs M2.5, so it sits on printed pegs instead of screws)
- Bambu Lab X2D printer, black and white PETG (housing in black)
- Soldering iron, solder, wire stripper, small screwdrivers (assumed)

## Ordered separately

| # | Part | Approx. | Where | Notes |
|---|---|---|---|---|
| 1 | VIEWE 9.3" 600×1600 HDMI bar display with UEDX6911 driver board, **without touch** (model UEDX60160093L-HMD-H) | $40 + shipping | [viewedisplay.com](https://viewedisplay.com/product/9-3-inch-600x1600-mipi-interface-hdmi-ips-tft-display/) or the VIEWE AliExpress store | Full-size HDMI input, USB-C for power. Ships from China. |

## Amazon

| # | Part | Qty | Approx. | Link | Notes |
|---|---|---|---|---|---|
| 2 | Micro-HDMI to HDMI cable, 30 cm, straight, male to male | 1 | €10 | [PNGKNYOCN 0.3 m](https://www.amazon.de/PNGKNYOCN-Micro-HDMI-Stecker-HDMI-Stecker-unterst%C3%BCtzt-dynamisches/dp/B0B772KF8S) | Pi 4 (micro-HDMI) to display board (full-size HDMI). The shortest straight male-to-male one I found. |
| 3 | 24 mm arcade buttons with built-in microswitch, 12 pcs in 6 colours (2 each) | 1 | €11 | [EG STARTS 12 × 24 mm mix](https://www.amazon.de/-/en/EG-STARTS-Buttons-Perfect-Joystick/dp/B075DCB7LT) | Sanwa OBSF-24 style, snap into a 24 mm hole. Only 2 white per pack: white for the flippers; start and launch take another colour. No cables included: you solder the wires straight onto the switch tabs. |
| 4 | Dupont jumper wires, 20 cm, set with female-female, male-female and male-male | 1 | €7 | [10Gtek 120 pcs](https://www.amazon.de/10Gtek-IOT-Accessories/dp/B09VNWRMFH) | Their female end pushes onto the Pi's GPIO pins, so nothing is soldered to the Pi. The other end gets cut off and soldered to the button wires, so female-female and male-female both work. |
| 5 | USB-A to USB-C cable, 20 cm (3-pack) | 1 | €7 | [ULIFTUS 20 cm](https://www.amazon.de/ULIFTUS-Kurz-USB-Kabel-Nylon/dp/B0CT8M8VYT) | Powers the display from a Pi USB port |
| 6 | Silicone wire, 22 AWG, 6 colours | 1 | €10 | [HuLuWa 22 AWG](https://www.amazon.de/-/en/HuLuWa-22AWG-Silicone-Colours-Colour/dp/B09GKGP9R3) | Button wiring |
| 7 | Heat-shrink tubing assortment (100 pcs) | 1 | €6 | [ChiliTec](https://www.amazon.de/ChiliTec-12000058-Chilitec-Schrumpfschlauch-Sortiment-100-teilig/dp/B003H9CJ1Y) | |
| 8 | M3 brass heat-set inserts (50 pcs) | 1 | €7 | [STCRERAG M3](https://www.amazon.de/STCRERAG-Gewindeeinsatz-Einpressmutter-Schmelzgewinde-Kunststoffteile/dp/B095VW7GBW) | Melted into the print with the soldering iron |
| 9 | Official Raspberry Pi 4 power supply, USB-C, 5.1 V 3 A | 1 | €10 | [Official Pi 4 PSU](https://www.amazon.de/Raspberry-Pi-offizielles-Netzteil-Model/dp/B07TMPC9FG) | **Optional.** The display datasheet gives 260 mA at full brightness, so your 2.5 A supply is enough (see the power budget below). Buy it only if the Pi shows the low-voltage warning. |

## Power budget

From the display datasheet (docs/UEDX60160093-HMD-H.pdf, section 2.5): 4.0–5.5 V, 260 mA at full backlight, 150 mA with the backlight off.

| Consumer | Current |
|---|---|
| Pi 4 running the game (peaks) | about 1.0–1.3 A |
| Display, full brightness | 0.26 A (the Pi's USB ports allow 1.2 A in total) |
| Buttons | close to 0 |
| **Total** | **about 1.6 A**, well under 2.5 A |

The datasheet's "recommended 5 V 1 A" is for a separate supply; VIEWE's own Pi instructions (section 4.1) power the display from a Pi USB port, the same as this build.

## Total

About €45–55 on Amazon (€55–65 with the optional power supply), plus about $40 and shipping for the display.

## Not needed any more

- Plunger parts: replaced by a launch button.
- Sound parts: no sound.
- Separate 5 V supply, DC jack, micro-USB pigtail, on/off switch: the Pi's own power supply plugs straight into the Pi through a cutout in the back wall.
- Rubber feet: the housing gets printed feet.
