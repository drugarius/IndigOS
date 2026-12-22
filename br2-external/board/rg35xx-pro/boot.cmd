# Fix A diagnostic U-Boot boot script:
# 1. Write a 16-byte breadcrumb file to BOOT (proves U-Boot read Partition 1!)
mw.l 0x42000000 0x4f4f4255
mw.l 0x42000004 0x4b4f5f54
fatwrite mmc 0:1 0x42000000 /uboot_ok.txt 8

# 2. Turn ON Green LED (PI12) and LCD Backlight (PD28)
gpio set PI12
gpio set PD28

# 3. Load Linux 7.3.5 kernel & RG35XX Pro Device Tree directly from FAT32 BOOT
fatload mmc 0:1 ${kernel_addr_r} /Image
fatload mmc 0:1 ${fdt_addr_r} /sun50i-h700-anbernic-rg35xx-pro.dtb

# 4. Boot Linux!
setenv bootargs "root=/dev/mmcblk0p2 rootwait rootfstype=ext4 console=tty0 console=ttyS0,115200 loglevel=7 panic=10"
booti ${kernel_addr_r} - ${fdt_addr_r}
