# Software: the flipper's Linux image

The Pi runs a small Linux system made only for the game (built with Buildroot,
in `os/`). It boots straight into the game in a few seconds, its system files
are read-only (pulling the plug is the normal way to switch it off), and it
updates itself from GitHub releases.

## First setup (once)

1. Download `flipper-vX.Y.Z.img.xz` from the latest
   [release](https://github.com/Timbogen/flipper/releases).
2. In **Raspberry Pi Imager**: *Choose Device* → Raspberry Pi 4, *Choose OS* →
   **Use custom** → the downloaded file, *Choose Storage* → the SD card.
   When it asks about OS customisation, choose **No** (the image ignores it).
3. Take the card out and put it back in: a drive called **bootfs** appears.
   Open `settings.txt` on it (TextEdit is fine, it is plain text) and fill in
   `WIFI_SSID` and `WIFI_PASSWORD`: your Wi-Fi, between the quotes.
4. Eject the card, put it in the Pi, plug in power. The game appears after
   about 10 seconds.

`settings.txt` stays on the card; change it the same way whenever needed.

## Buttons

| Button | Signal pin | GPIO | Ground pin beside it |
|---|---|---|---|
| Left flipper | 29 | 5 | 30 |
| Right flipper | 33 | 13 | 34 |
| Start | 26 | 7 | 25 |
| Launch | 40 | 21 | 39 |

Every button has two tabs: one goes to its signal pin, the other to ground. The
two plugs of a button sit side by side in one row across the header.

## Menu and settings on the flipper

Press **Launch** on the title screen or **Start** during a game, or tap the three
bars in the top right corner. A running game pauses and continues after a short
countdown. The flippers move, **Start** selects and
**Launch** goes back, or down one row on the keyboard. The menu opens with a picture of
VOID, Grand Prix, Comb, Floe, Abyss, Glim, Kettle, Tump, Magpie, Plop and Umzug to choose from; the flipper remembers the choice.
All but VOID and Plop need Start and Launch themselves, so hold both flippers for a second there to
open the menu during a game. *Settings* below the games leads to the rest: *Wi-Fi* lists the networks
nearby and asks for the password. It is saved on the card only once it has
worked. *Automatic updates* turns updates on or off and *Update now* looks for a
new version right away. *Reset high score* (or *Reset lap times*), *Leave the game* and *Switch off* ask
first. Once the screen is dark after switching off, wait 10 seconds before you
unplug the flipper; plug it back in to start it. The menu closes by itself
after 3 minutes, except while a game is paused.

If the display's touch USB cable is plugged into the Pi, tapping works too.
Networks that need a company login, WEP or WPA3 only are not listed.

## Updates

- The flipper checks GitHub a minute after switching on and every 6 hours.
- A new version is downloaded and written to the *other* half of the SD card
  while the game keeps running. The flipper restarts into it once nobody has
  played for 2 minutes.
- If the new version does not start the game properly, the flipper goes back
  to the previous version by itself.
- `AUTO_UPDATE="off"` in `settings.txt` or the settings menu turns this off.

## If you build your own

The released image trusts this project: it installs updates signed with the
project's key, and it accepts the maintainer's SSH key (`os/keys/authorized_keys`)
from the same network. To trust only yourself, turn updates off, or put your own
keys into `os/keys` and build the image with `os/build.sh`.

## For Claude: development notes

- `os/build.sh [version]`: builds `os/output/flipper-<version>.img.xz` and
  `.raucb` in Docker (Buildroot 2026.11, arm64 host, internal toolchain).
  First build about an hour; afterwards a few minutes.
- `os/release.sh vX.Y.Z`: tags and pushes; GitHub Actions
  (`.github/workflows/release.yml`) builds the image and publishes the release
  (about 2 hours). Releases are fully automatic from there. Each one also carries
  the licence texts and source code of the software in the image, which the GPL
  requires; leave both attached.
- Update signing: `os/keys/cert.pem` (public, in git) and `os/keys/key.pem`
  (private, not in git; also stored as the `RAUC_KEY` secret on GitHub).
  **`key.pem` must be kept**: without it no update can be installed on an
  existing flipper and its SD card has to be written again.
- SSH: `ssh root@flipper.local` with the key in `os/keys/authorized_keys`.
  Logs: `logread`, `/tmp/flipper.log`. Update by hand: `flipper-update --force`.
  Slot state: `rauc status`.
- Layout: partition 1 boot (FAT, firmware, U-Boot, `settings.txt`,
  `uboot.env`), 2 and 3 system slots A and B (ext4, read-only), 4 data (ext4:
  high score, lap times, SSH host keys, downloads).
- Updates replace only the system slots. A new U-Boot, `config.txt` or start logo
  (`board/flipper/logo.c`) reaches an existing flipper by copying the file to
  `/boot` (keep the old one next to it, there is no automatic fallback) or by
  writing the card again. Its saved `uboot.env` also overrides new defaults.
- Boot: firmware → U-Boot (`board/flipper/boot.cmd` picks the slot, 3 tries
  each) → kernel from the slot. `flipper-health` marks the slot good once the
  game has run for 20 s.
