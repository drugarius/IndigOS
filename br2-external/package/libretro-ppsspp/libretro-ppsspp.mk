################################################################################
#
# libretro-ppsspp
#
################################################################################

LIBRETRO_PPSSPP_VERSION = af53a71067915956c8eeb0439e30c5d23aa30bab
LIBRETRO_PPSSPP_SITE = https://github.com/hrydgard/ppsspp.git
LIBRETRO_PPSSPP_SITE_METHOD = git
LIBRETRO_PPSSPP_GIT_SUBMODULES = YES
LIBRETRO_PPSSPP_LICENSE = GPL-2.0
LIBRETRO_PPSSPP_DEPENDENCIES = mesa3d zlib ffmpeg
LIBRETRO_PPSSPP_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DLIBRETRO=ON \
	-DUSING_GLES2=ON \
	-DUSING_EGL=ON \
	-DPPSSPP_NO_X11=ON \
	-DUSING_X11_VULKAN=OFF \
	-DUSE_WAYLAND_WSI=OFF \
	-DHEADLESS=OFF \
	-DUNITTEST=OFF \
	-DUSE_DISCORD=OFF \
	-DUSE_FFMPEG=ON \
	-DUSE_SYSTEM_FFMPEG=ON \
	-DUSING_QT_UI=OFF \
	-DUSE_SYSTEM_ZLIB=ON \
	-DARM64=ON

define LIBRETRO_PPSSPP_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $$(find $(@D) -name ppsspp_libretro.so | head -n 1) \
		$(TARGET_DIR)/usr/lib/libretro/ppsspp_libretro.so
	cp -a $(@D)/lib/lib*.so* $(TARGET_DIR)/usr/lib/
endef

$(eval $(cmake-package))
