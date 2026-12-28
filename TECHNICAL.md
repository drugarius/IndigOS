# IndigOS Technical Reference & Architecture Notes (v2.0)

This document is the deep-dive companion to [README.md](README.md) for Linux developers, Buildroot tinkerers, and anyone curious about how IndigOS works under the hood on the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3, Mali-G31 MP2).

---

## 1. Software Stack & Versions

| Layer | Component | Details |
| :--- | :--- | :--- |
| **TF-A** | ARM Trusted Firmware `v2.12.0` | `sun50i_h616` BL31 |
| **Bootloader** | Mainline U-Boot `2026.01` | LPDDR3 1.2V timing (`uboot-lpddr3.defconfig`), TF1 & TF2 boot, AXP717 charge-only boot patch |
| **Kernel** | Mainline Linux `7.3.5` | Open-source H700 patches (ROCKNIX / linux-sunxi): Mali-G31 GPU OPP, H616 PWM backlight (`PD28`), AXP717 PMIC, `rtw88_8821cs` SDIO Wi-Fi, 480 MHz suspend OPP, plus custom `sun50i-h700-anbernic-rg35xx-pro.dts` (dual ADC joysticks, L3/R3, LPDDR3 1.2V `reg_dcdc3`, and corrected `PA2=X`/`PA3=Y` face-button pinout) |
| **GPU Driver** | Mesa Panfrost | OpenGL ES 3.1 over direct KMS/DRM/GBM (no X11 / no Wayland); unused build-time Clang/OpenCL libraries stripped in `post-build.sh` (~163 MB saved) |
| **Rootfs** | Buildroot `2026.02.3` LTS | BusyBox + glibc + `eudev`, 512 MB `ext4` rootfs + 64 MB `BOOT` (`FAT32`) + 64 MB expandable `ROMS` (`FAT32`) |
| **Memory** | 512 MB LZ4 `zram0` swap | Configured in `S90rg35xx-setup` (`echo lz4 > comp_algorithm`, `536870912` bytes, `swapon /dev/zram0`) |
| **Frontend** | RetroArch `v1.22.2` | Custom IndigOS Neon Ozone themes (`14..19`), `udev` input/joypad driver, `glcore` / `gl` KMS context, HTTPS Online Updater (`mbedTLS` + Mozilla CA bundle) |

---

## 2. Custom IndigOS C Utilities (`br2-external/package/rg35xx-launcher/`)

All utilities are pure C compiled with `-O2 -Wall -Wextra` and zero heavyweight GUI toolkit dependencies (no SDL/GTK/Qt/X11/Wayland in the launcher):

1. **`rg35xx-launcher` (`rg35xx-launcher.c` + `fb_ui.h` + `minigames.h` + `stb_truetype.h` + `stb_image.h`)**
   - **Direct `/dev/fb0` Graphical UI Engine (`fb_ui.h`):** Double-buffered 640×480 32-bit BGRA software renderer with anti-aliased TrueType glyph caching via `stb_truetype.h` (reuses RetroArch's already-installed `/usr/share/retroarch/assets/ozone/{bold,regular}.ttf` = 0 bytes of duplicate font storage; raw TTF files freed immediately after baking glyphs), `fb_draw_text_clipped` horizontal marquee scrolling, geometric star/battery/icon rendering, and live theme-matched Volume/Brightness pop-up OSD polling.
   - **6 Synced Themes & Live Font Scaling:** Switches live across 6 accent palettes (`indigo`, `crimson`, `emerald`, `gold`, `ocean`, `monochrome`), persisting to `/roms/config/theme` + `/etc/indigos-theme` and automatically writing matching `ozone_menu_color_theme` (`14..19`) into `/roms/config/retroarch.cfg`. Live `Text Size` switcher (`Compact` / `Standard` / `Large`, `/roms/config/ui_scale`) re-bakes glyph caches in ~25 ms with leak-free cleanup.
   - **Game Browser, Color Console Tags & Surprise Me!:** Scans `/roms/<System>/` with color-coded system badges, Favorites (`/roms/config/favorites.txt`), per-game core overrides (`/roms/config/core_overrides.txt`), `L1/R1` page jumps, `"Browse All Installed Cores..."`, and library-wide or per-system random ROM picker.
   - **Quick-Resume & Pick-Up-and-Play Boot:** Parses the last 5 valid unique entries from `/roms/playlists/builtin/content_history.lpl` and `/roms/config/last_drastic.txt`. Optional `Boot to Last Game` (`/roms/config/boot_last_game`) uses a `/tmp/indigos-boot-resume-done` tmpfs one-shot guard (prevents crash loops) plus live `EVIOCGKEY` `B`/`MENU`-hold bypass; `Auto Save & Load State` controls `savestate_auto_save` + `savestate_auto_load` directly in `retroarch.cfg`.
   - **First-Boot Welcome Card & Scavenger Hunt (`minigames.h`):** One-time interactive welcome modal (`/roms/config/welcomed_v2`) with marquee-scrolling tip cards and `BTN_MODE` exit. Includes 5 original direct-`/dev/fb0` mini-games unlocked via OS exploration bitmask (`/roms/config/minigames_unlocked`, plus `L1+R1+START` cheat code).
   - **Save & Config Backup:** Pipes `tar -cf - -C /roms saves states config playlists wifi.txt | gzip` to FAT32-safe `/roms/backups/indigos-backup-YYYYMMDD-HHMMSS.tar.gz` + `sync()`.
   - **Custom RTC + 12h/24h Clock + Optional SNTP:** Sets `CLOCK_REALTIME` via `clock_settime()`, writes hardware RTC via `/sbin/hwclock -w`, saves fallback epoch to `/roms/config/saved_time`, persists 12h/24h display preference to `/roms/config/clock_12h`, and implements a lightweight 48-byte RFC 4330 UDP SNTP client (`pool.ntp.org` / `time.google.com`, 3s timeout) triggered only on explicit `X` press.

2. **`rg35xx-splash` (`rg35xx-splash.c` + `stb_image.h`)**
   - Zero-dependency `/dev/fb0` 32-bit BGRA splash and live boot progress bar renderer.
   - Supports full image render (`rg35xx-splash <pct> <msg> [img]`) and sub-millisecond flicker-free `--bar-only` updates (`y = 400..480` only).
   - Built-in 640×480 JPEGs live in `/usr/share/indigos/splashes/` (`pixel.jpg`, `minimal.jpg`, `dystopian.jpg`, `console.jpg`, `prism.jpg`; ~124 KB total). Custom `/roms/config/boot.jpg` or `boot.png` images are aspect-ratio fitted cleanly onto pure black, with automatic fallback to `pixel.jpg`.

3. **`rg35xx-pad` (`rg35xx-pad.c`)**
   - Combines GPIO buttons and dual IIO ADC analog sticks into a single virtual `uinput` gamepad (`Anbernic RG35XX Pro Gamepad`).
   - Startup resting center calibration via `EVIOCGABS` clamped to `1750..2350`, deadzone `420`, 50ms hardware axis reconciliation when non-zero, and full axis re-zeroing on wake from `s2idle` sleep.
   - Handles ALSA speaker volume (`Vol+/-`), hardware PWM backlight (`Menu + Vol+/-` on `/sys/class/backlight/backlight/brightness`, 0–2499), short-tap `s2idle` sleep/wake, 2.5s safe power-off, and 1.5s `Menu + Select` force-quit.

---

## 3. Boot Sequence & Hardware-Verified Tuning

- **`sun50i-h700-anbernic-rg35xx-pro.dts`:**
  - Inherits `sun50i-h700-anbernic-rg35xx-plus.dts` and adds mainline `adc-joystick` / `io-channel-mux` / `gpio-mux`, `BTN_THUMBL`/`BTN_THUMBR`, PWM backlight (`PD28`), 1.2V LPDDR3 `reg_dcdc3`, and overrides upstream `rg35xx-2024.dts`'s swapped `PA2`/`PA3` face-button pins so physical `X (North)` maps to `PA2` (`BTN_NORTH 0x133`) and physical `Y (West)` maps to `PA3` (`BTN_WEST 0x134`) across the entire OS.
- **`S90rg35xx-setup`:**
  - Displays graphical boot splash (`15%`) → runs `fsck.fat -a` and mounts `/roms` (preferring TF2 `/dev/mmcblk1p3`, falling back to TF1 `/dev/mmcblk0p3`) → caches `/roms/config/{theme,splash}` onto `/etc/` for pre-`/roms` boot consistency → restores `/roms/config/saved_time` *only* if hardware RTC reports `< 2020` (`40%`).
  - Applies saved CPU Power Profile from `/roms/config/cpu_profile` against the hardware-verified H700 `cpufreq-dt` OPP table (`480, 720, 1008, 1104, 1200, 1320, 1416 MHz` + `1512 MHz` turbo boost):
    - `battery`: `schedutil`, `boost=0`, `scaling_max_freq=1008000`
    - `balanced` *(default)*: `schedutil`, `boost=0`, `scaling_max_freq=1416000`
    - `performance`: `boost=1`, `scaling_max_freq=1512000`, `governor=performance`
  - Activates 512 MB LZ4 `zram0` swap (`65%`) and initializes Allwinner H616 ALSA codec + saved volume/brightness (`80%`).
- **`S92rg35xx-pad`:**
  - Starts `rg35xx-pad` (`90%`), waits for `Anbernic RG35XX Pro Gamepad` in `/proc/bus/input/devices`, then runs `udevadm trigger --subsystem-match=input --action=add` and `udevadm settle --timeout=3` to prevent cold-boot `ID_INPUT_JOYSTICK` udev tagging races before `rg35xx-launcher` starts (`100%`).
- **`rg35xx-wifi`:**
  - Keeps `rtw88_8821cs` and `sshd` completely stopped at boot (0 RAM / 0 battery overhead).
  - Parses multiple `SSID` / `Password` pairs from `/roms/wifi.txt` into `/tmp/wpa_supplicant.conf` and persists per-device SSH host keys in `/roms/config/ssh/` (copied onto `/etc/ssh/` with strict `0600` permissions).

---

## 4. Custom RetroArch Patches (`br2-external/board/rg35xx-pro/patches/retroarch/`)

1. **`0001-udev-joypad-sync-on-syn-dropped.patch`:** Resynchronizes all buttons and axes on Linux `EV_SYN / SYN_DROPPED` events so buttons never get stuck after load spikes or wake.
2. **`0002-drm-ctx-release-dropped-gbm-buffer.patch`:** Releases dropped GBM front buffers in `drm_ctx.c` (`gbm_surface_lock_front_buffer` + `gbm_surface_release_buffer`) when `interval == 0` fast-forward drops frames — prevents Mesa 26 Panfrost's 3-buffer swapchain from exhausting and stalling at 0% CPU in `ppoll()`.
3. **`0003-gfx-widgets-handheld-sizing-and-translucency.patch`:** Tunes Ozone widget sizing for 640×480 handheld displays (`BASE_FONT_SIZE = 25.0f`, `MSG_QUEUE_FONT_SIZE = 25.0f`, `DEFAULT_BACKDROP = 0.55f`, `msg_queue_bg * 0.72f`) since Ozone does not use XMB's `menu_widget_scale_factor`.
4. **`0004-ozone-indigos-themes.patch`:** Adds 6 custom pitch-black (`#000000`) + dark obsidian sidebar (`#202024`) + bright white text + pulsing neon glow border Ozone themes (`14..19`: `indigos_indigo`, `indigos_crimson`, `indigos_emerald`, `indigos_gold`, `indigos_ocean`, `indigos_mono`) with matching PNG border sets (~16 KB each) synced automatically from IndigOS Settings.

---

## 5. Buildroot External Tree & Core Locking (`post-build.sh`)

- All 18 built-in libretro cores are built from source in `br2-external/package/libretro-*/` and automatically locked via `touch "${core}.lck"` in `post-build.sh`, protecting custom Mali-G31 builds from RetroArch's *"Update Installed Cores"* action (`core_updater_auto_backup = "true"` is also enabled).
- `post-build.sh` builds `/etc/ssl/certs/ca-certificates.crt` from Mozilla CA certs for `mbedTLS` HTTPS downloads and trims unused Mesa build-time Clang/OpenCL artifacts (`libclang*`, `libLLVMSPIRV*`, `clc`).
- `mednafen_pce_fast_libretro.info` maps `pce|zip|chd|cue|ccd|iso|bin` (omitting `.sgx`) with `pce_fast_cdimagecache` disabled by default for 1 GB RAM safety.

---

## 6. Reproducible Container Build

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

To iterate quickly on the launcher, gamepad daemon, or splash binary without rebuilding the full image:

```bash
./build.sh rg35xx-launcher-rebuild all
```

The final partitioned SD card image is generated at `output/images/sdcard.img` via `genimage.cfg`.
