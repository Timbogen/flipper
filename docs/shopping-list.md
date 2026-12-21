# Shopping list

Prices are rough estimates (December 2026), not checked against the live pages.
Amazon links were found by web search; check the listing before ordering.

## Already owned

- Raspberry Pi 4 B with a 5 V 3 A USB-C power supply, microSD card, heatsinks (the Pi 3 stays as a spare)
- M3 screws for the cabinet and M2.5 hardware for the display assembly
- Bambu Lab X2D printer, black and white PETG (housing in black)
- Soldering iron, solder, wire stripper, small screwdrivers (assumed)

## Display

| # | Part | Approx. | Where | Notes |
|---|---|---|---|---|
| 1 | ELECROW 10.1" 720×1520 HDMI display (1520×720 in the listing), capacitive touch, 260 × 130 mm outline | €90 | [Amazon.de B0HBV6BLNP](https://www.amazon.de/dp/B0HBV6BLNP) | The MPI1010 reports 1540×720 at 60 Hz on macOS. The game renders at 720×1540 in portrait. HDMI input, USB-C for power; the touch USB port stays unplugged. Comes with Pi 4 adapters, 1 m cables and M2.5 standoffs for bolting a Pi to its back. See the [cabinet and print projects](../cad/README.md). |

## Amazon

| # | Part | Qty | Approx. | Link | Notes |
|---|---|---|---|---|---|
| 2 | HuaLiSiJi USB-C panel extension, 90 Degree Angle, 0.3 m | 1 | €9.99 | [Amazon.de B0FSQ8WNML](https://www.amazon.de/dp/B0FSQ8WNML) | Rear power inlet for the 10.1-inch cabinet. Use the supplied rigid HDMI bridge for video. [Mounting notes](../cad/README.md#rear-power-socket) |
| 3 | 24 mm arcade buttons with built-in microswitch, 12 pcs in 6 colours (2 each) | 1 | €11 | [EG STARTS 12 × 24 mm mix](https://www.amazon.de/-/en/EG-STARTS-Buttons-Perfect-Joystick/dp/B075DCB7LT) | Sanwa OBSF-24 style, snap into a 24 mm hole. Two white flippers, black Start (front left), red Launch (front right). No cables included: you solder the wires straight onto the switch tabs. |
| 4 | Dupont jumper wires, 20 cm, set with female-female, male-female and male-male | 1 | €7 | [10Gtek 120 pcs](https://www.amazon.de/10Gtek-IOT-Accessories/dp/B09VNWRMFH) | Their female end pushes onto the Pi's GPIO pins, so nothing is soldered to the Pi. The other end gets cut off and soldered to the button wires, so female-female and male-female both work. |
| 5 | USB-A to USB-C cable, 20 cm (3-pack) | 1 | €7 | [ULIFTUS 20 cm](https://www.amazon.de/ULIFTUS-Kurz-USB-Kabel-Nylon/dp/B0CT8M8VYT) | Powers the display from a Pi USB port |
| 6 | Silicone wire, 22 AWG, 6 colours | 1 | €10 | [HuLuWa 22 AWG](https://www.amazon.de/-/en/HuLuWa-22AWG-Silicone-Colours-Colour/dp/B09GKGP9R3) | Button wiring |
| 7 | Heat-shrink tubing assortment (100 pcs) | 1 | €6 | [ChiliTec](https://www.amazon.de/ChiliTec-12000058-Chilitec-Schrumpfschlauch-Sortiment-100-teilig/dp/B003H9CJ1Y) | |
| 8 | M3 brass heat-set inserts (50 pcs) | 1 | €7 | [STCRERAG M3](https://www.amazon.de/STCRERAG-Gewindeeinsatz-Einpressmutter-Schmelzgewinde-Kunststoffteile/dp/B095VW7GBW) | Melted into the print with the soldering iron |

## Assembly supplies

- PETG-compatible adhesive for the shell seams, rear bracket and base strip
- Thin gasket material allowing 0.4 mm compressed thickness
- The four corner feet print as part of the shell. The rear USB-C extension
  carries power to the Pi, which powers the display over USB.
