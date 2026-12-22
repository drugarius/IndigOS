# Include custom packages (RetroArch, libretro cores, etc.) added under package/
include $(sort $(wildcard $(BR2_EXTERNAL_RG35XX_PRO_PATH)/package/*/*.mk))
