# Include custom packages (RetroArch, libretro cores, etc.) added under package/
include $(sort $(wildcard $(BR2_EXTERNAL_RG35XX_PRO_PATH)/package/*/*.mk))

# Mesa 26.0.1 Panfrost only needs host mesa_clc/panfrost_compile at build time,
# NOT target libLLVM.so at runtime (saves ~62 MB and prevents Mono/LLVM symbol crashes).
MESA3D_CONF_OPTS := $(filter-out -Dllvm=enabled,$(MESA3D_CONF_OPTS)) -Dllvm=disabled
