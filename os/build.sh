#!/bin/sh
# Builds the flipper Linux image in Docker.
#
#   os/build.sh [version]          e.g. os/build.sh v0.1.0   (default: dev)
#   os/build.sh dev menuconfig     any other Buildroot make target
#
# Output: os/output/flipper-<version>.img.xz (for Raspberry Pi Imager) and
# os/output/flipper-<version>.raucb (update bundle for GitHub releases).
# Needs os/keys/key.pem + cert.pem (update signing) and authorized_keys (SSH).
set -e
cd "$(dirname "$0")/.."
VERSION="${1:-dev}"; shift 2>/dev/null || true
for f in key.pem cert.pem authorized_keys; do
	[ -f "os/keys/$f" ] || { echo "missing os/keys/$f" >&2; exit 1; }
done
docker image inspect flipper-builder >/dev/null 2>&1 || docker build -t flipper-builder os/docker
for v in flipper-br flipper-out flipper-dl; do docker volume create $v >/dev/null; done
# FLIPPER_CACHE: folder for downloads and compiler cache (the CI keeps it between runs)
DL="flipper-dl"
if [ -n "$FLIPPER_CACHE" ]; then mkdir -p "$FLIPPER_CACHE"; chmod a+rwx "$FLIPPER_CACHE"; DL="$FLIPPER_CACHE"; fi
mkdir -p os/output && chmod a+rwx os/output
TTY=""; [ -t 1 ] && TTY="-t"
docker run --rm $TTY \
	-v flipper-br:/br -v flipper-out:/out -v "$DL":/dl -v "$PWD":/src \
	-e FLIPPER_RELEASE="$VERSION" -e FLIPPER_KEYS=/src/os/keys -e BR2_DL_DIR=/dl \
	flipper-builder sh -ec '
		cd /br
		[ -d buildroot ] || git clone -q --depth 1 -b 2026.11 https://gitlab.com/buildroot.org/buildroot.git
		cd buildroot
		make -s O=/out BR2_EXTERNAL=/src/os/external flipper_defconfig
		if [ $# -gt 0 ]; then make O=/out "$@"; exit; fi
		make O=/out flipper-dirclean host-uboot-tools-rebuild rpi-firmware-rebuild >/dev/null
		make O=/out
		cp /out/images/flipper-$FLIPPER_RELEASE.img.xz /out/images/flipper-$FLIPPER_RELEASE.raucb /src/os/output/
	' sh "$@"
ls -la os/output
