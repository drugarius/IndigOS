################################################################################
#
# rg35xx-launcher
#
################################################################################

RG35XX_LAUNCHER_SITE = $(BR2_EXTERNAL_RG35XX_PRO_PATH)/package/rg35xx-launcher/src
RG35XX_LAUNCHER_SITE_METHOD = local
RG35XX_LAUNCHER_LICENSE = CC-BY-NC-SA-4.0

define RG35XX_LAUNCHER_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -Wall -Wextra -O2 \
		$(@D)/rg35xx-launcher.c -lm -o $(@D)/rg35xx-launcher
	$(TARGET_CC) $(TARGET_CFLAGS) -Wall -Wextra -O2 \
		$(@D)/rg35xx-pad.c -o $(@D)/rg35xx-pad
	$(TARGET_CC) $(TARGET_CFLAGS) -Wall -Wextra -O2 \
		$(@D)/rg35xx-splash.c -lm -o $(@D)/rg35xx-splash
endef

define RG35XX_LAUNCHER_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/rg35xx-launcher \
		$(TARGET_DIR)/usr/bin/rg35xx-launcher
	$(INSTALL) -D -m 0755 $(@D)/rg35xx-pad \
		$(TARGET_DIR)/usr/bin/rg35xx-pad
	$(INSTALL) -D -m 0755 $(@D)/rg35xx-splash \
		$(TARGET_DIR)/usr/bin/rg35xx-splash
endef

$(eval $(generic-package))
