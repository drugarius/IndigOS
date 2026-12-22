################################################################################
#
# retroarch
#
################################################################################

RETROARCH_VERSION = v1.22.2
RETROARCH_SITE = $(call github,libretro,RetroArch,$(RETROARCH_VERSION))
RETROARCH_LICENSE = GPL-3.0
RETROARCH_LICENSE_FILES = COPYING
RETROARCH_DEPENDENCIES = host-pkgconf mesa3d libdrm alsa-lib eudev zlib mbedtls

define RETROARCH_CONFIGURE_CMDS
	(cd $(@D); \
		$(TARGET_CONFIGURE_OPTS) \
		PKG_CONF_PATH="$(PKG_CONFIG_HOST_BINARY)" \
		PKG_CONFIG="$(PKG_CONFIG_HOST_BINARY)" \
		./configure \
			--prefix=/usr \
			--host=$(GNU_TARGET_NAME) \
			--enable-kms \
			--enable-egl \
			--enable-opengles \
			--enable-opengles3 \
			--enable-opengles3_1 \
			--enable-opengl_core \
			--enable-alsa \
			--enable-udev \
			--enable-zlib \
			--enable-threads \
			--enable-rgui \
			--enable-ozone \
			--disable-x11 \
			--disable-wayland \
			--disable-vulkan \
			--disable-pulse \
			--disable-jack \
			--disable-oss \
			--disable-sdl \
			--disable-sdl2 \
			--disable-qt \
			--disable-ffmpeg \
			--disable-discord \
			--enable-networking \
			--enable-ssl \
			--disable-cheevos \
			--enable-update_cores \
			--enable-online_updater \
			--disable-libusb \
			--disable-systemd \
			--disable-dbus \
	)
endef

define RETROARCH_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		CC="$(TARGET_CC)" \
		CXX="$(TARGET_CXX)" \
		V=0
endef

define RETROARCH_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/retroarch $(TARGET_DIR)/usr/bin/retroarch
endef

$(eval $(generic-package))
