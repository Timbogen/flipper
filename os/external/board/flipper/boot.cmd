# U-Boot script: pick slot A (partition 2) or B (partition 3) for RAUC.
# Each slot gets 3 boot attempts; Linux resets the counter once the game runs.

test -n "${BOOT_ORDER}" || env set BOOT_ORDER "A B"
test -n "${BOOT_A_LEFT}" || env set BOOT_A_LEFT 3
test -n "${BOOT_B_LEFT}" || env set BOOT_B_LEFT 3

env set bootpart
env set raucslot
for BOOT_SLOT in "${BOOT_ORDER}"; do
  if test "x${bootpart}" != "x"; then
    # already found one
    true
  elif test "x${BOOT_SLOT}" = "xA"; then
    if test ${BOOT_A_LEFT} -gt 0; then
      setexpr BOOT_A_LEFT ${BOOT_A_LEFT} - 1
      env set bootpart 2
      env set raucslot A
    fi
  elif test "x${BOOT_SLOT}" = "xB"; then
    if test ${BOOT_B_LEFT} -gt 0; then
      setexpr BOOT_B_LEFT ${BOOT_B_LEFT} - 1
      env set bootpart 3
      env set raucslot B
    fi
  fi
done

if test -n "${bootpart}"; then
  saveenv
else
  echo "No slot left to try: resetting both and starting over"
  env set BOOT_A_LEFT 3
  env set BOOT_B_LEFT 3
  saveenv
  reset
fi

env set bootargs "root=/dev/mmcblk0p${bootpart} rootfstype=ext4 ro rootwait rauc.slot=${raucslot} video=HDMI-A-1:600x1600@60 console=tty3 quiet loglevel=3 logo.nologo vt.global_cursor_default=0 panic=5"
load mmc 0:${bootpart} ${kernel_addr_r} boot/Image
# Device tree from the firmware (with the overlays from config.txt applied)
booti ${kernel_addr_r} - ${fdt_addr}
