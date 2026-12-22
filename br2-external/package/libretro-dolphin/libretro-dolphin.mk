################################################################################
#
# libretro-dolphin
#
################################################################################

LIBRETRO_DOLPHIN_VERSION = 66244e60306b33616efd2026ed7f4a8ca9704d46
LIBRETRO_DOLPHIN_SITE = https://github.com/libretro/dolphin.git
LIBRETRO_DOLPHIN_SITE_METHOD = git
LIBRETRO_DOLPHIN_GIT_SUBMODULES = YES
LIBRETRO_DOLPHIN_LICENSE = GPL-2.0+
LIBRETRO_DOLPHIN_SUPPORTS_IN_SOURCE_BUILD = NO
LIBRETRO_DOLPHIN_DEPENDENCIES = mesa3d zlib libevdev
LIBRETRO_DOLPHIN_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DBUILD_SHARED_LIBS=OFF \
	-DCMAKE_CXX_FLAGS="$(TARGET_CXXFLAGS) -fpermissive" \
	-DLIBRETRO=ON \
	-DLINUX=ON \
	-DENABLE_X11=OFF \
	-DENABLE_NOGUI=OFF \
	-DENABLE_QT=OFF \
	-DENABLE_TESTS=OFF \
	-DENABLE_ANALYTICS=OFF \
	-DENABLE_AUTOUPDATE=OFF \
	-DENABLE_CLI_TOOL=OFF \
	-DUSE_DISCORD_PRESENCE=OFF \
	-DUSE_MGBA=OFF \
	-DUSE_UPNP=OFF \
	-DUSE_SYSTEM_LIBS=OFF

define LIBRETRO_DOLPHIN_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/buildroot-build/dolphin_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/dolphin_libretro.so
	mkdir -p $(TARGET_DIR)/usr/share/dolphin-sys
	cp -a $(@D)/Data/Sys/* $(TARGET_DIR)/usr/share/dolphin-sys/
endef

$(eval $(cmake-package))
