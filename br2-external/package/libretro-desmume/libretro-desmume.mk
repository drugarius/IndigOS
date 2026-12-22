################################################################################
#
# libretro-desmume
#
################################################################################

LIBRETRO_DESMUME_VERSION = 95b4d798731caa809125b6c3c11d17cc332ff6ef
LIBRETRO_DESMUME_SITE = $(call github,libretro,desmume,$(LIBRETRO_DESMUME_VERSION))
LIBRETRO_DESMUME_LICENSE = GPL-2.0
LIBRETRO_DESMUME_DEPENDENCIES = zlib

define LIBRETRO_DESMUME_DISABLE_PCAP_AND_GL
	$(SED) 's/defined(WEBOS)/1/' $(@D)/desmume/src/wifi.cpp
	$(SED) 's/LIBS := -lpthread -lGL -lpcap/LIBS := -lpthread/' $(@D)/desmume/src/frontend/libretro/Makefile.libretro
	$(SED) 's/CXXFLAGS += -DHAVE_OPENGL -std=gnu++11/CXXFLAGS += -std=gnu++11/' $(@D)/desmume/src/frontend/libretro/Makefile.libretro
	$(SED) 's/DESMUME_OPENGL = 1/DESMUME_OPENGL = 0/' $(@D)/desmume/src/frontend/libretro/Makefile.libretro
	$(SED) 's/DESMUME_OPENGL_CORE = 1/DESMUME_OPENGL_CORE = 0/' $(@D)/desmume/src/frontend/libretro/Makefile.libretro
endef
LIBRETRO_DESMUME_POST_PATCH_HOOKS += LIBRETRO_DESMUME_DISABLE_PCAP_AND_GL

define LIBRETRO_DESMUME_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D)/desmume/src/frontend/libretro \
		-f Makefile.libretro \
		platform=unix \
		ARCH=arm64 \
		DESMUME_JIT=0 \
		DESMUME_JIT_ARM=0 \
		DESMUME_OPENGL=0 \
		DESMUME_OPENGL_CORE=0 \
		CC="$(TARGET_CC)" \
		CXX="$(TARGET_CXX)" \
		AR="$(TARGET_AR)"
endef

define LIBRETRO_DESMUME_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/desmume/src/frontend/libretro/desmume_libretro.so \
		$(TARGET_DIR)/usr/lib/libretro/desmume_libretro.so
endef

$(eval $(generic-package))
