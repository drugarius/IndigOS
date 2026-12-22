################################################################################
#
# libretro-sameboy
#
################################################################################

LIBRETRO_SAMEBOY_VERSION = aa158a889a48b538a0302873704a34577c8eb67d
LIBRETRO_SAMEBOY_SITE = $(call github,libretro,SameBoy,$(LIBRETRO_SAMEBOY_VERSION))
LIBRETRO_SAMEBOY_LICENSE = MIT

define LIBRETRO_SAMEBOY_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/libretro \
		platform=unix \
		CC="$(TARGET_CC)" \
		AR="$(TARGET_AR)"
endef

define LIBRETRO_SAMEBOY_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/libretro/sameboy_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/sameboy_libretro.so
endef

$(eval $(generic-package))
