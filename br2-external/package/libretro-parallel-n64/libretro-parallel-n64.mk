################################################################################
#
# libretro-parallel-n64
#
################################################################################

LIBRETRO_PARALLEL_N64_VERSION = df52ac47ba39cc9708ce493cd046950d8a51c886
LIBRETRO_PARALLEL_N64_SITE = $(call github,libretro,parallel-n64,$(LIBRETRO_PARALLEL_N64_VERSION))
LIBRETRO_PARALLEL_N64_LICENSE = GPL-2.0
LIBRETRO_PARALLEL_N64_DEPENDENCIES = mesa3d zlib

define LIBRETRO_PARALLEL_N64_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) \
		platform=unix \
		ARCH=aarch64 \
		WITH_DYNAREC=aarch64 \
		FORCE_GLES=1 \
		HAVE_THR_AL=1 \
		CC="$(TARGET_CC)" \
		CXX="$(TARGET_CXX)" \
		AR="$(TARGET_AR)"
endef

define LIBRETRO_PARALLEL_N64_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/parallel_n64_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/parallel_n64_libretro.so
endef

$(eval $(generic-package))
