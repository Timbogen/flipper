################################################################################
#
# flipper: the game, built from game/ in this repository
#
################################################################################

FLIPPER_VERSION = local
FLIPPER_SITE = $(BR2_EXTERNAL_FLIPPER_PATH)/../../game
FLIPPER_SITE_METHOD = local
FLIPPER_LICENSE = MIT
FLIPPER_DEPENDENCIES = sdl2 libgpiod2 host-pkgconf

define FLIPPER_BUILD_CMDS
	rm -f $(@D)/flipper
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) $(TARGET_CONFIGURE_OPTS) GPIO=1 flipper
endef

define FLIPPER_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/flipper $(TARGET_DIR)/usr/bin/flipper
endef

$(eval $(generic-package))
