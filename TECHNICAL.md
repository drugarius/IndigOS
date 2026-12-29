# IndigOS Technical Reference & Architecture Notes (v2.1)

This document is the deep-dive companion to [README.md](README.md) for Linux developers, Buildroot tinkerers, and anyone curious about how IndigOS works under the hood on the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3, Mali-G31 MP2).

---

## 1. Software Stack & Dual Editions

| Layer | Component | Details |
| :--- | :--- | :--- |
| **TF-A** | ARM Trusted Firmware `v2.12.0` | `sun50i_h616` BL31 |
| **Bootloader** | Mainline U-Boot `2026.01` | LPDDR3 1.2V 672 MHz timing (`uboot-lpddr3.defconfig`), TF1 & TF2 boot, AXP717 charge-only boot patch |
| **Kernel** | Mainline Linux `7.3.5` | Open-source H700 patches (ROCKNIX / linux-sunxi): Mali-G31 GPU OPP, H616 PWM backlight (`PD28`), AXP717 PMIC, `rtw88_8821cs` SDIO Wi-Fi, 480 MHz suspend OPP, SquashFS/FUSE/OverlayFS/loop, plus custom `sun50i-h700-anbernic-rg35xx-pro.dts` (dual ADC joysticks, L3/R3, LPDDR3 1.2V `reg_dcdc3`, and corrected `PA2=X`/`PA3=Y` face-button pinout) |
| **GPU Driver** | Mesa `26.0.1` Panfrost | OpenGL ES 3.1 over direct KMS/DRM/GBM (no X11 / no Wayland). Built with `-Dllvm=disabled` via `br2-external/external.mk` (host `mesa_clc`/`panfrost_compile` only; zero target `libLLVM.so`, saving ~62 MB on top of the ~163 MB Clang/OpenCL trim and preventing Mono/LLVM symbol collisions) |
| **Rootfs** | Buildroot `2026.02.3` LTS | **Lite (`rg35xx_pro_defconfig`):** 512 MB `ext4` (`~290 MB` used, `102 MB` `.img.gz`). **PortMaster (`rg35xx_pro_portmaster_defconfig`):** 640 MB `ext4` (`~333 MB` used, `120 MB` `.img.gz`) adding `bash`, `python3`+`requests`/`certifi`, `SDL2_image`/`mixer`/`ttf`, `OpenAL`, `libvorbis`, `mpg123`, `speex`, `fontconfig`, `libtinfo.so.6`, `curl`, `rsync`, `squashfs-tools`, `procps-ng`, and `util-linux` (`mount`/`losetup`/`mountpoint`) |
| **Memory** | 512 MB LZ4 `zram0` swap | Configured in `S90rg35xx-setup` (`echo lz4 > comp_algorithm`, `536870912` bytes, `swapon /dev/zram0`) |
| **Frontend** | RetroArch `v1.22.2` | Custom IndigOS Neon Ozone themes (`14..19`), `udev` input/joypad driver, `glcore` / `gl` KMS context, HTTPS Online Updater (`mbedTLS` + Mozilla CA bundle) |

---

## 2. Custom IndigOS C Utilities (`br2-external/package/rg35xx-launcher/`)

All utilities are pure C compiled with `-O2 -Wall -Wextra` and zero heavyweight GUI toolkit dependencies (no SDL/GTK/Qt/X11/Wayland in the launcher):

1. **`rg35xx-launcher` (`rg35xx-launcher.c` + `fb_ui.h` + `minigames.h` + `stb_truetype.h` + `stb_image.h`)**
   - **Direct `/dev/fb0` Graphical UI Engine (`fb_ui.h`):** Double-buffered 640×480 32-bit BGRA software renderer with anti-aliased TrueType glyph caching via `stb_truetype.h` (reuses RetroArch's `/usr/share/retroarch/assets/ozone/{bold,regular}.ttf` = 0 bytes of duplicate font storage), `fb_draw_text_clipped` horizontal marquee scrolling, geometric icon rendering, and live theme-matched Volume/Brightness pop-up OSD polling.
   - **6 Synced Themes & Live Font Scaling:** Switches live across 6 accent palettes (`indigo`, `crimson`, `emerald`, `gold`, `ocean`, `monochrome`), persisting to `/roms/config/theme` + `/etc/indigos-theme` and automatically writing matching `ozone_menu_color_theme` (`14..19`) into `/roms/config/retroarch.cfg`. Live `Text Size` switcher (`Compact` / `Standard` / `Large`, `/roms/config/ui_scale`) re-bakes glyph caches in ~25 ms.
   - **Game Browser, Color Console Tags, Auto-Detected PortMaster & Surprise Me!:** Scans `/roms/<System>/` with color-coded system badges, Favorites (`/roms/config/favorites.txt`), per-game core overrides (`/roms/config/core_overrides.txt`), `L1/R1` page jumps, auto-detected `PortMaster & Ports` (`PM` badge, hidden automatically on Lite when `/roms/ports/` has no `.sh` scripts), and library-wide or per-system random ROM picker.
   - **Quick-Resume & Pick-Up-and-Play Boot:** Parses the last 5 valid unique entries from `/roms/playlists/builtin/content_history.lpl` and `/roms/config/last_drastic.txt`. Optional `Boot to Last Game` (`/roms/config/boot_last_game`) uses a `/tmp/indigos-boot-resume-done` tmpfs one-shot guard plus live `EVIOCGKEY` `B`/`MENU`-hold bypass; `Auto Save & Load State` controls `savestate_auto_save` + `savestate_auto_load` in `retroarch.cfg`.
   - **First-Boot Welcome Card & Scavenger Hunt (`minigames.h`):** One-time interactive welcome modal (`/roms/config/welcomed_v2`) with marquee-scrolling tip cards and 5 original direct-`/dev/fb0` mini-games unlocked via OS exploration bitmask (`/roms/config/minigames_unlocked`).
   - **Save & Config Backup:** Pipes `tar -cf - -C /roms saves states config playlists wifi.txt | gzip` to FAT32-safe `/roms/backups/indigos-backup-YYYYMMDD-HHMMSS.tar.gz` + `sync()`.
   - **Custom RTC + 12h/24h Clock + Optional SNTP:** Sets `CLOCK_REALTIME` via `clock_settime()`, writes hardware RTC via `/sbin/hwclock -w`, saves fallback epoch to `/roms/config/saved_time`, persists 12h/24h preference to `/roms/config/clock_12h`, and implements a 48-byte RFC 4330 UDP SNTP client (`pool.ntp.org` / `time.google.com`) triggered only on explicit `X` press.

2. **`rg35xx-splash` (`rg35xx-splash.c` + `stb_image.h`)**
   - Zero-dependency `/dev/fb0` 32-bit BGRA splash and live boot progress bar renderer (`--bar-only` updates `y = 400..480` only).
   - Built-in 640×480 JPEGs live in `/usr/share/indigos/splashes/` (~124 KB total), with custom `/roms/config/boot.{jpg,png}` aspect-ratio fitting and safe fallback.

3. **`rg35xx-pad` (`rg35xx-pad.c`)**
   - Combines GPIO buttons and dual IIO ADC analog sticks into a single virtual `uinput` gamepad (`Anbernic RG35XX Pro Gamepad`).
   - **v2.1 Dual-Stick Calibration Fix:** Handles both `0..4096` (`ABS_X`, `ABS_Y`, `ABS_RY`) and `-4096..0` (`ABS_RX`) ADC ranges properly in `scale_axis()`, startup `EVIOCGABS` resting-center calibration, live poll loop, and 50ms hardware reconciliation, with corrected hardware sign inversions (`ABS_Y` and `ABS_RX` negated; `ABS_X` and `ABS_RY` direct) so both sticks report standard Linux/SDL2 polarity (`Up = -`, `Down = +`, `Left = -`, `Right = +`).
   - Handles ALSA speaker volume (`Vol+/-`), hardware PWM backlight (`Menu + Vol+/-`, 0–2499), short-tap `s2idle` sleep/wake, 2.5s safe power-off, and 1.5s `Menu + Select` force-quit.

---

## 3. PortMaster Integration (`br2-external/board/rg35xx-pro/portmaster-hooks/`)

Installed into `/usr/share/indigos-portmaster/` ONLY on PortMaster Edition builds and auto-synced onto `/roms/ports/PortMaster/` at boot by `S90rg35xx-setup`:

- **`mod_IndigOS.txt` + `indigos_gamecontrollerdb.txt`:** Configures KMSDRM + ALSA + `SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0x1209/0x3500` + `ANALOG_STICKS=2` and overrides `get_controls()` so ports load our ~600-byte RG35XX Pro controller mapping instead of the 250+ KB global `gamecontrollerdb.txt` (prevents Linux's 128 KB `MAX_ARG_STRLEN` / `E2BIG` error on ports like OpenMW that export `SDL_GAMECONTROLLERCONFIG`).
- **`libgl_IndigOS.txt`:** Auto-detects Allwinner H700's dual-card DRM layout (`card0` = `1800000.gpu` Panfrost render-only; `card1` = `platform-display-engine-card` `sun4i-drm`) and sets `LIBGL_FB=0` when `SDL_VIDEODRIVER=kmsdrm` so `gl4es` shares SDL2's GBM context cleanly.
- **`launch_hooks.txt`:** Waits for/terminates `pmsplash` (`love.aarch64`) before `pugwash` opens KMSDRM and redirects `TMPDIR` to `/roms/ports/PortMaster/tmp` on SD storage so large runtime/port downloads never exhaust tmpfs RAM.
- **`Install_PortMaster.sh`:** One-click official downloader fetching `PortMaster.zip` from `PortsMaster/PortMaster-GUI` GitHub releases over Wi-Fi and wiring all IndigOS hooks automatically.

---

## 4. Boot Sequence & Hardware-Verified Tuning

- **`sun50i-h700-anbernic-rg35xx-pro.dts`:**
  - Inherits `sun50i-h700-anbernic-rg35xx-plus.dts` and adds mainline `adc-joystick` / `io-channel-mux` / `gpio-mux`, `BTN_THUMBL`/`BTN_THUMBR`, PWM backlight (`PD28`), 1.2V LPDDR3 `reg_dcdc3`, and corrected `PA2=X` / `PA3=Y` face-button pins.
- **`S90rg35xx-setup`:**
  - Displays graphical boot splash → runs `fsck.fat -a` and mounts `/roms` (preferring TF2 `/dev/mmcblk1p3`, falling back to TF1 `/dev/mmcblk0p3`) → caches `/roms/config/{theme,splash}` → restores fallback RTC time if `< 2020` → applies saved CPU Power Profile (`battery` 1.0 GHz, `balanced` 1.42 GHz `schedutil`, `performance` 1.51 GHz turbo) → enables 512 MB LZ4 `zram0` → unmutes Allwinner H616 ALSA codec + saved volume/brightness.
- **`S92rg35xx-pad`:**
  - Starts `rg35xx-pad`, waits for `Anbernic RG35XX Pro Gamepad` in `/proc/bus/input/devices`, and runs `udevadm trigger` + `udevadm settle` before `rg35xx-launcher` starts.
- **`rg35xx-wifi`:**
  - Keeps `rtw88_8821cs` and `sshd` stopped at boot (0 RAM/battery overhead), supports multiple `SSID`/`Password` pairs in `/roms/wifi.txt`, and persists SSH host keys in `/roms/config/ssh/`.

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

To iterate quickly on the launcher, gamepad daemon, or splash binary without rebuilding the full image:

```bash
./build.sh rg35xx-launcher-rebuild all
```

The final partitioned SD card image is generated at `output/images/sdcard.img` via `genimage.cfg`.
