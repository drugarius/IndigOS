#!/bin/bash
# One-click official PortMaster installer for IndigOS PortMaster Edition.
# Requires Wi-Fi ON (Settings -> Wi-Fi). Downloads the latest official
# PortMaster release from GitHub and wires up IndigOS hooks automatically.
set -e

clear > /dev/tty0 2>/dev/null || true
printf "\n\n  IndigOS PortMaster Installer\n  ----------------------------\n\n" > /dev/tty0 2>/dev/null || true
printf "  Downloading latest official PortMaster from GitHub...\n  (Make sure Wi-Fi is turned ON in Settings!)\n\n" > /dev/tty0 2>/dev/null || true

TMP="/roms/ports/.pm-install-tmp"
rm -rf "$TMP"
mkdir -p "$TMP"

URL="https://github.com/PortsMaster/PortMaster-GUI/releases/latest/download/PortMaster.zip"
if ! curl -fL --connect-timeout 15 --max-time 300 "$URL" -o "$TMP/PortMaster.zip" 2>&1; then
  printf "  Download failed! Please turn Wi-Fi ON and try again.\n" > /dev/tty0 2>/dev/null || true
  rm -rf "$TMP"
  sleep 4
  exit 1
fi

printf "  Extracting PortMaster into /roms/ports/PortMaster...\n" > /dev/tty0 2>/dev/null || true
unzip -oq "$TMP/PortMaster.zip" -d /roms/ports/
rm -rf "$TMP"

# Create PortMaster.sh launcher if not included at root
if [ ! -f /roms/ports/PortMaster.sh ] && [ -f /roms/ports/PortMaster/PortMaster.sh ]; then
  cp /roms/ports/PortMaster/PortMaster.sh /roms/ports/PortMaster.sh
fi
chmod +x /roms/ports/PortMaster.sh 2>/dev/null || true

# Install IndigOS PortMaster hooks
if [ -d /usr/share/indigos-portmaster ]; then
  mkdir -p /roms/ports/PortMaster/indigos /roms/ports/PortMaster/tmp
  cp -f /usr/share/indigos-portmaster/mod_IndigOS.txt /roms/ports/PortMaster/
  cp -f /usr/share/indigos-portmaster/indigos_gamecontrollerdb.txt /roms/ports/PortMaster/
  cp -f /usr/share/indigos-portmaster/libgl_IndigOS.txt /roms/ports/PortMaster/
  cp -f /usr/share/indigos-portmaster/launch_hooks.txt /roms/ports/PortMaster/indigos/
fi

# Remove one-time installer script now that PortMaster.sh is installed
rm -f /roms/ports/Install_PortMaster.sh
sync

printf "\n  PortMaster installed! Launching PortMaster...\n" > /dev/tty0 2>/dev/null || true
sleep 2
exec /bin/bash /roms/ports/PortMaster.sh
