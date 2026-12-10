#!/bin/sh
# Runs after all packages are installed into the root file system.
#   FLIPPER_RELEASE  release tag, e.g. v0.1.0 (default: dev)
#   FLIPPER_KEYS     folder with cert.pem (update signing) and authorized_keys (SSH)
set -e
TARGET="$1"
BOARD="$(dirname "$0")"

echo "${FLIPPER_RELEASE:-dev}" > "$TARGET/etc/flipper-version"

# Mount point for the data partition (git does not keep empty folders)
mkdir -p "$TARGET/data"

# SSH host keys live on the data partition, so they survive updates
ln -snf /data/dropbear "$TARGET/etc/dropbear"

# Update signing certificate and SSH key
install -D -m 0644 "$FLIPPER_KEYS/cert.pem" "$TARGET/etc/rauc/keyring.pem"
install -D -m 0600 "$FLIPPER_KEYS/authorized_keys" "$TARGET/root/.ssh/authorized_keys"
chmod 0700 "$TARGET/root/.ssh"

# U-Boot keeps its environment in uboot.env on the boot partition
ENV_SIZE=$(sed -n 's/^CONFIG_ENV_SIZE=//p' "$BUILD_DIR"/uboot-*/.config | head -1)
echo "/boot/uboot.env 0x0000 ${ENV_SIZE:-0x4000}" > "$TARGET/etc/fw_env.config"

# No login prompts on the screen: the game owns it
rm -f "$TARGET/etc/init.d/S40network"
