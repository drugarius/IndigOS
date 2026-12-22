################################################################################
#
# libretro-flycast
#
################################################################################

LIBRETRO_FLYCAST_VERSION = 6c97987589022eb883dcdc02c02ed69f1c44d247
LIBRETRO_FLYCAST_SITE = https://github.com/flyinghead/flycast.git
LIBRETRO_FLYCAST_SITE_METHOD = git
LIBRETRO_FLYCAST_GIT_SUBMODULES = YES
LIBRETRO_FLYCAST_LICENSE = GPL-2.0
LIBRETRO_FLYCAST_DEPENDENCIES = mesa3d zlib
LIBRETRO_FLYCAST_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DLIBRETRO=ON \
	-DUSE_GLES=ON \
	-DUSE_VULKAN=OFF \
	-DUSE_OPENMP=OFF \
	-DENABLE_CTEST=OFF

define LIBRETRO_FLYCAST_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $$(find $(@D) -name flycast_libretro.so | head -n 1) \
		$(TARGET_DIR)/usr/lib/libretro/flycast_libretro.so
endef

$(eval $(cmake-package))
