#!/bin/bash
# Builds the SD card image and the signed update bundle.
set -e
BOARD="$(dirname "$0")"
VERSION="${FLIPPER_RELEASE:-dev}"
cd "$BINARIES_DIR"

# Boot partition: firmware, device trees, U-Boot, boot script, settings file
cp "$BOARD/settings.txt" settings.txt
FILES=()
for f in *.dtb rpi-firmware/*; do
	[ -e "$f" ] || continue
	[ "$(basename "$f")" = "cmdline.txt" ] && continue
	FILES+=("$f")
done
FILES+=(u-boot.bin boot.scr settings.txt)
BOOT_FILES=$(printf '\\t\\t\\t"%s",\\n' "${FILES[@]}")
sed "s|#BOOT_FILES#|${BOOT_FILES}|" "$BOARD/genimage.cfg.in" > genimage.cfg

# Empty data partition
rm -f data.ext4
"$HOST_DIR/sbin/mkfs.ext4" -q -F -L data data.ext4 512M

ROOTPATH_TMP="$(mktemp -d)"
trap 'rm -rf "$ROOTPATH_TMP"' EXIT
rm -rf "$BUILD_DIR/genimage.tmp"
genimage --rootpath "$ROOTPATH_TMP" --tmppath "$BUILD_DIR/genimage.tmp" \
	--inputpath "$BINARIES_DIR" --outputpath "$BINARIES_DIR" --config genimage.cfg

# Update bundle for RAUC
rm -rf bundle && mkdir bundle
cp rootfs.ext4 bundle/
cat > bundle/manifest.raucm <<MANIFEST
[update]
compatible=flipper-pi4
version=${VERSION}

[bundle]
format=verity

[image.rootfs]
filename=rootfs.ext4
MANIFEST
rm -f "flipper-${VERSION}.raucb"
"$HOST_DIR/bin/rauc" bundle --cert="$FLIPPER_KEYS/cert.pem" --key="$FLIPPER_KEYS/key.pem" \
	bundle "flipper-${VERSION}.raucb"

# SD card image for Raspberry Pi Imager
rm -f "flipper-${VERSION}.img.xz"
xz -T0 -6 -c sdcard.img > "flipper-${VERSION}.img.xz"
ls -la "flipper-${VERSION}".*
