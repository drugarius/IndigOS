#!/bin/sh
set -e

BOARD_DIR="$(dirname "$0")"

# Stage extlinux.conf and compile boot.scr into BINARIES_DIR for FAT32 BOOT partition
install -D -m 0644 "${BOARD_DIR}/extlinux.conf" "${BINARIES_DIR}/extlinux.conf"
"${HOST_DIR}/bin/mkimage" -C none -A arm -T script -d "${BOARD_DIR}/boot.cmd" "${BINARIES_DIR}/boot.scr"

# Identify OS cleanly as IndigOS 2.2 (used by PortMaster device_info.txt & System Info)
EDITION="Lite"
if [ -x "${TARGET_DIR}/bin/bash" ] && [ -x "${TARGET_DIR}/usr/bin/python3" ]; then
  EDITION="PortMaster"
fi
cat > "${TARGET_DIR}/etc/os-release" << EOF
NAME="IndigOS"
VERSION="2.2 (${EDITION})"
ID=indigos
VERSION_ID=2.2
PRETTY_NAME="IndigOS 2.2 ${EDITION} (Anbernic RG35XX Pro)"
HOME_URL="https://github.com/drugarius/IndigOS"
EOF

# Seed clean-shutdown sentinel so even first boot skips slow fsck.fat scans
touch "${TARGET_DIR}/etc/indigos-clean"

# Keep sshd OFF at boot (started on-demand via rg35xx-wifi) and allow root login + SFTP
if [ -f "${TARGET_DIR}/etc/init.d/S50sshd" ]; then
  chmod -x "${TARGET_DIR}/etc/init.d/S50sshd"
fi
if [ -f "${TARGET_DIR}/etc/ssh/sshd_config" ]; then
  sed -i 's/^#*PermitRootLogin.*/PermitRootLogin yes/' "${TARGET_DIR}/etc/ssh/sshd_config"
  grep -q '^PermitRootLogin yes' "${TARGET_DIR}/etc/ssh/sshd_config" || echo 'PermitRootLogin yes' >> "${TARGET_DIR}/etc/ssh/sshd_config"
fi

# Trim unused build-time Clang/OpenCL files pulled in alongside Mesa (~163 MB saved).
rm -rf "${TARGET_DIR}/usr/share/clc" \
       "${TARGET_DIR}/usr/lib"/libclang*.so* \
       "${TARGET_DIR}/usr/lib"/libLLVMSPIRV*.so* \
       "${TARGET_DIR}/usr/bin/diagtool" \
       "${TARGET_DIR}/usr/bin/llvm-spirv"

# When Mesa Panfrost is built with -Dllvm=disabled (zero libLLVM links in libgallium),
# also remove unused target libLLVM (~62 MB saved, and avoids Mono/LLVM symbol collisions).
GALLIUM_SO=$(ls "${TARGET_DIR}/usr/lib"/libgallium-*.so 2>/dev/null | head -n 1 || true)
if [ -n "$GALLIUM_SO" ] && ! "${HOST_DIR}/bin/aarch64-buildroot-linux-gnu-readelf" -d "$GALLIUM_SO" 2>/dev/null | grep -q "libLLVM"; then
  rm -rf "${TARGET_DIR}/usr/lib"/libLLVM*.so* \
         "${TARGET_DIR}/usr/lib"/libSPIRV-Tools*.so*
fi

# Provide libtinfo.so.6 compatibility symlink (termlib symbols live in libncurses.so.6)
if [ -e "${TARGET_DIR}/usr/lib/libncurses.so.6" ] && [ ! -e "${TARGET_DIR}/usr/lib/libtinfo.so.6" ]; then
  ln -sf libncurses.so.6 "${TARGET_DIR}/usr/lib/libtinfo.so.6"
fi

# Install IndigOS PortMaster hooks & crackle-free OpenAL config ONLY on PortMaster Edition (keeps Lite untouched!)
if [ "$EDITION" = "PortMaster" ] && [ -d "${BOARD_DIR}/portmaster-hooks" ]; then
  mkdir -p "${TARGET_DIR}/usr/share/indigos-portmaster"
  install -m 0644 "${BOARD_DIR}/portmaster-hooks/mod_IndigOS.txt" "${TARGET_DIR}/usr/share/indigos-portmaster/"
  install -m 0644 "${BOARD_DIR}/portmaster-hooks/indigos_gamecontrollerdb.txt" "${TARGET_DIR}/usr/share/indigos-portmaster/"
  install -m 0644 "${BOARD_DIR}/portmaster-hooks/libgl_IndigOS.txt" "${TARGET_DIR}/usr/share/indigos-portmaster/"
  install -m 0644 "${BOARD_DIR}/portmaster-hooks/launch_hooks.txt" "${TARGET_DIR}/usr/share/indigos-portmaster/"
  install -m 0755 "${BOARD_DIR}/portmaster-hooks/Install_PortMaster.sh" "${TARGET_DIR}/usr/share/indigos-portmaster/"

  # Eliminate OpenAL/ALSA buffer-underrun audio crackling in Morrowind, Stardew, and PortMaster games
  mkdir -p "${TARGET_DIR}/etc/openal"
  cat > "${TARGET_DIR}/etc/openal/alsoft.conf" << 'ALEOF'
[general]
drivers = alsa
frequency = 44100
sample-type = int16
period_size = 2048
periods = 4

[alsa]
mmap = false
ALEOF
else
  rm -rf "${TARGET_DIR}/usr/share/indigos-portmaster" "${TARGET_DIR}/etc/openal"
fi

# Lock all built-in IndigOS libretro cores so Online Updater never overwrites
# our custom Mali-G31 Panfrost / H700 builds when users click "Update Installed Cores".
for core in "${TARGET_DIR}/usr/lib/libretro/"*_libretro.so; do
  [ -f "$core" ] && touch "${core}.lck"
done

# Ensure SSL CA bundle exists for RetroArch Online Updater (mbedTLS)
if [ -d "${TARGET_DIR}/usr/share/ca-certificates/mozilla" ] && [ ! -s "${TARGET_DIR}/etc/ssl/certs/ca-certificates.crt" ]; then
  mkdir -p "${TARGET_DIR}/etc/ssl/certs"
  cat "${TARGET_DIR}/usr/share/ca-certificates/mozilla/"*.crt > "${TARGET_DIR}/etc/ssl/certs/ca-certificates.crt"
fi
