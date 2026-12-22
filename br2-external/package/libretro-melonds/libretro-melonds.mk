################################################################################
#
# libretro-melonds
#
################################################################################

LIBRETRO_MELONDS_VERSION = 4081e8358e66f1ea11879560be6b813dfeaab75a
LIBRETRO_MELONDS_SITE = $(call github,libretro,melonDS,$(LIBRETRO_MELONDS_VERSION))
LIBRETRO_MELONDS_LICENSE = GPL-3.0

define LIBRETRO_MELONDS_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		platform=unix \
		ARCH=arm64 \
		JIT_ARCH=aarch64 \
		HAVE_JIT=1 \
		HAVE_OPENGL=0 \
		DISABLE_OPENGL=1 \
		CC="$(TARGET_CC)" \
		CXX="$(TARGET_CXX)" \
		AR="$(TARGET_AR)"
endef

define LIBRETRO_MELONDS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/melonds_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/melonds_libretro.so
endef

$(eval $(generic-package))
