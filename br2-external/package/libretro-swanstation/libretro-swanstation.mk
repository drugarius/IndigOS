################################################################################
#
# libretro-swanstation
#
################################################################################

LIBRETRO_SWANSTATION_VERSION = c79458aa0b1ec2b19705e4d1f2a9971db9b2590e
LIBRETRO_SWANSTATION_SITE = $(call github,libretro,swanstation,$(LIBRETRO_SWANSTATION_VERSION))
LIBRETRO_SWANSTATION_LICENSE = GPL-3.0
LIBRETRO_SWANSTATION_DEPENDENCIES = mesa3d zlib
LIBRETRO_SWANSTATION_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DBUILD_SHARED_LIBS=OFF

define LIBRETRO_SWANSTATION_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $$(find $(@D) -name swanstation_libretro.so | head -n 1) \
		$(TARGET_DIR)/usr/lib/libretro/swanstation_libretro.so
endef

$(eval $(cmake-package))
