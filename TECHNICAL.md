# IndigOS Technical Reference & Architecture Notes (v2.2)

This document is the deep-dive companion to [README.md](README.md) for Linux developers, Buildroot tinkerers, and anyone curious about how IndigOS works under the hood on the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3, Mali-G31 MP2).

---

## 1. Software Stack & Dual Editions

| Layer | Component | Details |
| :--- | :--- | :--- |
| **TF-A** | ARM Trusted Firmware `v2.12.0` | `sun50i_h616` BL31 |
| **Bootloader** | Mainline U-Boot `2026.01` | LPDDR3 1.2V 672 MHz timing (`uboot-lpddr3.defconfig`), TF1 & TF2 boot, AXP717 charge-only boot patch |
| **Kernel** | Mainline Linux `7.3.5` | Open-source H700 patches (ROCKNIX / linux-sunxi): Mali-G31 GPU OPP, H616 PWM backlight (`PD28`), AXP717 PMIC, `rtw88_8821cs` SDIO Wi-Fi, 480 MHz suspend OPP, FAT32/exFAT/SquashFS/FUSE/OverlayFS/loop, plus custom `sun50i-h700-anbernic-rg35xx-pro.dts` (dual ADC joysticks, L3/R3, LPDDR3 1.2V `reg_dcdc3`, and corrected `PA2=X`/`PA3=Y` face-button pinout) |
| **GPU Driver** | Mesa `26.0.1` Panfrost | OpenGL ES 3.1 over direct KMS/DRM/GBM (no X11 / no Wayland). Built with `-Dllvm=disabled` via `br2-external/external.mk` (host `mesa_clc`/`panfrost_compile` only; zero target `libLLVM.so`, saving ~62 MB on top of the ~163 MB Clang/OpenCL trim and preventing Mono/LLVM symbol collisions) |
| **Rootfs** | Buildroot `2026.02.3` LTS | **Lite (`rg35xx_pro_defconfig`):** 512 MB `ext4` (`~290 MB` used, `103 MB` `.img.gz`), includes `iw 6.17` for on-device Wi-Fi scanning. **PortMaster (`rg35xx_pro_portmaster_defconfig`):** 640 MB `ext4` (`~334 MB` used, `121 MB` `.img.gz`) adding `bash`, `python3`+`requests`/`certifi`, `SDL2_image`/`mixer`/`ttf`, `OpenAL` (+ tuned `/etc/openal/alsoft.conf`), `libvorbis`, `mpg123`, `speex`, `fontconfig`, `libtinfo.so.6`, `curl`, `rsync`, `squashfs-tools`, `procps-ng`, and `util-linux` |
| **Memory** | 512 MB LZ4 `zram0` swap | Configured asynchronously in `S90rg35xx-setup` (`echo lz4 > comp_algorithm`, `536870912` bytes, `swapon /dev/zram0`) |
| **Frontend** | RetroArch `v1.22.2` | Custom IndigOS Neon Ozone themes (`14..19`), `udev` input/joypad driver, `glcore` / `gl` KMS context, HTTPS Online Updater (`mbedTLS` + Mozilla CA bundle), UDP network commands (`127.0.0.1:55355`) for volume/brightness/low-battery OSD toasts |

---

## 2. Custom IndigOS C Utilities (`br2-external/package/rg35xx-launcher/`)

All utilities are pure C compiled with `-O2 -Wall -Wextra` (0 warnings) and zero heavyweight GUI toolkit dependencies (no SDL/GTK/Qt/X11/Wayland in the launcher):

1. **`rg35xx-launcher` (`rg35xx-launcher.c` + `fb_ui.h` + `minigames.h` + `stb_truetype.h` + `stb_image.h`)**
   - **Direct `/dev/fb0` Graphical UI Engine (`fb_ui.h`):** Double-buffered 640×480 32-bit BGRA software renderer with anti-aliased TrueType glyph caching via `stb_truetype.h`, horizontal marquee scrolling, geometric icons, live Volume/Brightness pop-up OSD, and bright red **`LOW XX%`** top-bar warning pill whenever battery is ≤15% and discharging.
   - **Clean Home & Categorized Settings:** Home Screen puts **`Browse Games`** at Row 0, followed by `Resume Last Game`, `RetroArch`, `DraStic`, `Settings` (with live `Wi-Fi ON` badge), and `Power`. Settings is grouped into **`System`** (`System Info`, `Hardware RAM Test`, `CPU Profile Mode`, `Date & Time`, `Debug Logging`, `Live RAM Overlay`, `Button & Stick Tester`), **`Customization`** (`Accent Theme`, `Text Size`, `Boot Splash`), **`Game Options`** (`Boot to Last Game`, `Auto Save & Load State`, `SD Card Transfer`, `Backup Saves & Configs`), and **`Wi-Fi & SSH/SFTP`**.
   - **Dual-SD (`TF1 + TF2`) Merged Library & Graphical SD Card Transfer:** Automatically detects `/roms2` (FAT32 or exFAT) via `st_dev` comparison against `/`. `scan_system_roms()` and `count_system_roms()` merge `/roms/<SYS>` and `/roms2/<SYS>` alphabetically (including `S_ISREG` filtering + 1-level ROM subfolder scanning) across Browse Games, DraStic, Surprise Me!, and Favorites with green `SD2` badges. Graphical **SD Card Transfer** streams files and recursive subfolders in 256 KB chunks to `.indigos_part` with live progress bars, `fsync()`, exact byte-size verification before unlinking source, and a pure-C **`relink_moved_paths()`** engine (works on both Lite and PortMaster with zero Python dependency) that atomically updates moved paths and `scan_content_dir` across `/roms/playlists/*.lpl`, `/roms/playlists/builtin/*.lpl`, `favorites.txt`, and `last_drastic.txt`.
   - **On-Device Wi-Fi Manager & On-Screen Keyboard:** Invokes `rg35xx-wifi scan` (ephemeral radio scan), presents a theme-matched 3-page on-screen keyboard (`abc`, `ABC`, `123/!@#` with `DEL`, `SPACE`, `DONE`), supports open networks (`__OPEN__`), manual hidden-SSID entry, saved network management, and live-streams `[1/4]` → `[4/4]` connection steps onto the connecting card.
   - **Built-In Hardware RAM Health Test (`run_ram_health_test`):** Allocates up to 512 MB (`MemAvailable - 140 MB` cap) in 16 MB chunks, writes `0xFFFFFFFF`, pauses 120 ms for retention dwell, reads back every 32-bit word, translates faulty pages to physical addresses via `/proc/self/pagemap`, reports `RAM HEALTHY!` or exact faulty range + `xor_mask`, and writes `/roms/ram-health-report.txt` with a suggested `no-map` Device Tree fence.
   - **Save & Config Backup:** Pipes `tar -cf - -C /roms saves states config playlists wifi.txt | gzip` to `/roms/backups/indigos-backup-YYYYMMDD-HHMMSS.tar.gz` and automatically mirrors a copy to `/roms2/backups/` whenever TF2 is mounted.

2. **`rg35xx-splash` (`rg35xx-splash.c` + `stb_image.h`)**
   - Zero-dependency `/dev/fb0` 32-bit BGRA splash and live boot progress bar renderer (`--bar-only` updates `y = 400..480` only).

3. **`rg35xx-pad` (`rg35xx-pad.c`)**
   - Combines GPIO buttons and dual IIO ADC analog sticks into a single virtual `uinput` gamepad (`Anbernic RG35XX Pro Gamepad`) with full `0..4096` / `-4096..0` dual-stick calibration and 50 ms axis reconciliation.
   - Handles ALSA speaker volume (`Vol+/-`), hardware PWM backlight (`Menu + Vol+/-`, 0–2499), short-tap `s2idle` sleep/wake, 2.5s safe power-off, and 1.5s `Menu + Select` force-quit.
   - **v2.2 4-Layer Low Battery Watcher:** Polls `/sys/class/power_supply/battery/{capacity,status}` every 5s (zero extra wakeups inside the existing 200 ms `poll()` loop): sends RetroArch UDP `SHOW_MSG` toasts at ≤15%, ≤10%, and repeating ≤5%, blinks hardware LEDs (`green:power` PI12 + `green:status` PI11) across all engines, and triggers clean `trigger_clean_poweroff()` (`QUIT` + `sync` + `/sbin/poweroff`) after 2 consecutive readings at ≤3%.

---

## 3. PortMaster Integration (`br2-external/board/rg35xx-pro/portmaster-hooks/`)

Installed into `/usr/share/indigos-portmaster/` ONLY on PortMaster Edition builds and auto-synced onto `/roms/ports/PortMaster/` at boot by `S90rg35xx-setup`:

- **`mod_IndigOS.txt` + `indigos_gamecontrollerdb.txt`:** Configures KMSDRM + ALSA + `SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x1209/0x3500` + `ANALOG_STICKS=2` and overrides `get_controls()` so ports load our ~600-byte RG35XX Pro controller mapping instead of the 250+ KB global `gamecontrollerdb.txt` (prevents Linux's 128 KB `MAX_ARG_STRLEN` / `E2BIG` error on ports like OpenMW).
- **`libgl_IndigOS.txt`:** Auto-detects Allwinner H700's dual-card DRM layout (`card0` = `1800000.gpu` Panfrost; `card1` = `sun4i-drm`) and sets `LIBGL_FB=0` when `SDL_VIDEODRIVER=kmsdrm`.
- **`launch_hooks.txt`:** Cleans up `pmsplash` before `pugwash` opens KMSDRM and redirects `TMPDIR` to `/roms/ports/PortMaster/tmp`.
- **`/etc/openal/alsoft.conf`:** Configures OpenAL Soft (`drivers = alsa`, `frequency = 44100`, `sample-type = int16`, `period_size = 2048`, `periods = 4`, `mmap = false`) to eliminate ALSA buffer-underrun audio crackling.
- **`Install_PortMaster.sh`:** One-click official downloader fetching `PortMaster.zip` from `PortsMaster/PortMaster-GUI` GitHub releases over Wi-Fi.

---

## 4. ~3-Second Fast Boot & Dual-SD Mount (`S90rg35xx-setup`)

- **Clean-Shutdown Sentinel (`/etc/indigos-clean`):** Written during clean `stop` (after unmounting `/roms2`, before `/etc/inittab`'s `umount -a -r` cleanly unmounts `/roms`) and seeded at build time in `post-build.sh`.
- **Smart Mount (`mount_fat_smart()`):** Clean boots skip slow unconditional `fsck.fat -a` scans (mounting 64 GB TF1 + 128 GB TF2 in ~0.05s instead of 30–116s!). Unclean boots (hard Reset / dead battery) automatically show `"Checking & repairing SD cards..."` and run `fsck.fat -a`; any card that fails to mount or mounts read-only also triggers automatic `fsck.fat -a` recovery.
- **Background Init:** `zram0` swap, Allwinner H616 ALSA codec unmute, and diagnostic log dumps (`boot.log`, plus full `input.log`/`audio.log` when `/roms/debug` exists) run asynchronously in a background subshell so `rg35xx-launcher` opens immediately (~3 seconds from power-on!).
- **`rg35xx-wifi`:** Keeps `rtw88_8821cs` and `sshd` stopped at boot, uses 0.15s–0.2s link polling + fast DHCP (`udhcpc -i wlan0 -n -q -t 6 -T 2`), streams `[1/4]` → `[4/4]` live progress lines, and supports ephemeral `scan` that powers the radio right back off if Wi-Fi was off.

---

## 5. Custom RetroArch Patches (`br2-external/board/rg35xx-pro/patches/retroarch/`)

1. **`0001-udev-joypad-sync-on-syn-dropped.patch`:** Resynchronizes all buttons/axes on `EV_SYN / SYN_DROPPED`.
2. **`0002-drm-ctx-release-dropped-gbm-buffer.patch`:** Releases dropped GBM front buffers in `drm_ctx.c` during `interval == 0` fast-forward on Mesa 26 Panfrost.
3. **`0003-gfx-widgets-handheld-sizing-and-translucency.patch`:** Tunes Ozone widget font size and backdrop translucency for 640×480 handheld screens.
4. **`0004-ozone-indigos-themes.patch`:** Adds 6 pitch-black + pulsing neon glow Ozone themes (`14..19`) synced automatically from IndigOS Settings.

---

## 6. Reproducible Container Build

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .

# IndigOS Lite:
./build.sh rg35xx_pro_defconfig
./build.sh

# IndigOS PortMaster Edition:
./build.sh rg35xx_pro_portmaster_defconfig
./build.sh
```

The final partitioned SD card image is generated at `output/images/sdcard.img` via `genimage.cfg`.
