#!/bin/sh
set -e

BOARD_DIR="$(dirname "$0")"

# Stage extlinux.conf and compile boot.scr into BINARIES_DIR for FAT32 BOOT partition
install -D -m 0644 "${BOARD_DIR}/extlinux.conf" "${BINARIES_DIR}/extlinux.conf"
"${HOST_DIR}/bin/mkimage" -C none -A arm -T script -d "${BOARD_DIR}/boot.cmd" "${BINARIES_DIR}/boot.scr"

# Keep sshd OFF at boot (started on-demand via rg35xx-wifi) and allow root login + SFTP
if [ -f "${TARGET_DIR}/etc/init.d/S50sshd" ]; then
  chmod -x "${TARGET_DIR}/etc/init.d/S50sshd"
fi
if [ -f "${TARGET_DIR}/etc/ssh/sshd_config" ]; then
  sed -i 's/^#*PermitRootLogin.*/PermitRootLogin yes/' "${TARGET_DIR}/etc/ssh/sshd_config"
  grep -q '^PermitRootLogin yes' "${TARGET_DIR}/etc/ssh/sshd_config" || echo 'PermitRootLogin yes' >> "${TARGET_DIR}/etc/ssh/sshd_config"
fi

# Trim unused build-time Clang/OpenCL files pulled in alongside Mesa (~163 MB saved;
# Mesa Panfrost GLES3 only needs libLLVM.so and libSPIRV-Tools.so at runtime).
rm -rf "${TARGET_DIR}/usr/share/clc" \
       "${TARGET_DIR}/usr/lib"/libclang*.so* \
       "${TARGET_DIR}/usr/lib"/libLLVMSPIRV*.so* \
       "${TARGET_DIR}/usr/bin/diagtool" \
       "${TARGET_DIR}/usr/bin/llvm-spirv"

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
