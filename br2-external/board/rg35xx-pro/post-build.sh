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
