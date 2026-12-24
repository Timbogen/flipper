include $(sort $(wildcard $(BR2_EXTERNAL_FLIPPER_PATH)/package/*/*.mk))

# The VOID logo instead of U-Boot's, in the spot where the title screen shows it
# (the panel is mounted sideways, so "right" is the top), and no text over it.
define FLIPPER_UBOOT_LOGO
	cp $(BR2_EXTERNAL_FLIPPER_PATH)/board/flipper/logo.bmp $(@D)/drivers/video/u_boot_logo.bmp
	$(SED) 's/video_bmp_display(dev, map_to_sysmem(data), .*, true)/video_bmp_display(dev, map_to_sysmem(data), -132, 120, true)/' \
		$(@D)/drivers/video/video-uclass.c
	# Draw right away; use the firmware's real line length; and start the screen
	# even though the console settings below do not name it
	$(SED) '/video_bmp_display(dev, map_to_sysmem(data)/a\	video_sync(dev, true);' \
		$(@D)/drivers/video/video-uclass.c
	$(SED) 's/^	uc_priv->ysize = h;/&\n	uc_priv->line_length = pitch;/' \
		$(@D)/drivers/video/bcm2835.c
	$(SED) 's/if (!IS_ENABLED(CONFIG_SYS_CONSOLE_IS_IN_ENV)) {/if (1) {/' \
		$(@D)/common/stdio.c
	$(SED) 's/^stdin=.*/stdin=serial/; s/^stdout=.*/stdout=serial/; s/^stderr=.*/stderr=serial/' \
		$(@D)/board/raspberrypi/rpi/rpi.env
endef
UBOOT_POST_PATCH_HOOKS += FLIPPER_UBOOT_LOGO
