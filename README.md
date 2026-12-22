# IndigOS (v1.1) - Anbernic RG35XX Pro (AI-Assisted Project)

**IndigOS** is a minimal, fast-booting (~5 second) custom Linux OS built from scratch for the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3 RAM, Mali-G31).

Boots straight into a lightweight custom framebuffer launcher with clean RetroArch (Ozone UI), **18 pre-tuned libretro cores**, live accent themes, optional Online Core Downloader, and optional standalone DraStic support - no heavy desktop environments, no bloat, and zero background Wi-Fi drain.

---

## Screenshots (Captured Directly from RG35XX Pro 640x480 Hardware)

| Main Launcher (`#4B0082` Indigo + Live RAM) | Settings & Live Themes (`Amber Gold`) |
| :---: | :---: |
| ![IndigOS Main Launcher](screenshots/01-indigos-launcher.png) | ![IndigOS Settings & Themes](screenshots/05-settings-themes.png) |

| Scrollable Installed Cores (`Ocean Blue`) | Loading Screen |
| :---: | :---: |
| ![IndigOS Installed Cores](screenshots/06-installed-cores.png) | ![IndigOS Loading Screen](screenshots/02-loading-smiley.png) |

---

## What's New in v1.1
- **49 MB Smaller Download (`129 MB` `.img.gz` vs `178 MB` in v1.0.5):** Safely trimmed ~163 MB of unused build-time Clang/OpenCL files while keeping full Mesa Panfrost GLES 3.1 + Ozone UI icons intact, leaving over **100 MB free** on the 512 MB OS partition.
- **5 New Pre-Tuned Cores (18 Built-In Total):** Added **SNES** (`Snes9x`), **NES** (`FCEUmm`), **Sega Genesis / Master System / Game Gear / Sega CD** (`Genesis Plus GX`), **PC Engine / TurboGrafx-16** (`Beetle PCE FAST`), and **Sega Dreamcast** (`Flycast` compiled with Panfrost GLES3 + ARM64 dynarec).
- **RetroArch Online Updater & Core Downloader (HTTPS):** Built with `mbedTLS` + Mozilla CA certificates pointing at `buildbot.libretro.com/nightly/linux/aarch64/latest/`. All **18 built-in IndigOS cores are locked (`.lck`)** so *"Update Installed Cores"* can never accidentally overwrite our custom Mali-G31 builds, and `core_updater_auto_backup` is enabled by default.
  > **Warning:** Generic 3D cores downloaded from the Online Updater are untested on the H700/Mali-G31 and may be unstable or crash. Stick to our locked built-in 3D cores, and use the Core Downloader primarily for extra 2D/retro systems (Atari, Arcade FBNeo, WonderSwan, Neo Geo Pocket, MSX, etc.).
- **Full-Width 74-Column Launcher + Settings & Themes Menu:**
  - Switch between **6 live accent themes** (**Indigo**, **Crimson**, **Emerald**, **Amber Gold**, **Ocean Blue**, **Monochrome**), persisted across reboots in `/roms/config/theme`.
  - One-click **Debug Logging `[ON/OFF]`** toggle (`/roms/debug`).
  - One-click **Live RAM Overlay `[ON/OFF]`** toggle (displays live RAM & Swap at the top of the launcher and as a compact top-right pill inside RetroArch games so you can immediately tell if a game is hitting the 1 GB RAM ceiling).
- **Clean 2-Page System Info:** Page 1 shows Kernel, live CPU MHz/governor, SoC Temp (C), Battery %/Voltage (V), aligned Memory & Swap table, and Storage. Press **A / Right** for Page 2: a scrollable numbered list of all installed libretro cores.
- **Active 512 MB LZ4 zram Swap:** Fixed BusyBox `swapon` flag so compressed zram swap activates reliably at every boot for extra headroom in heavy cores.
- **Multi-Network Wi-Fi + Persistent Per-Device SSH Host Keys:** List multiple SSID/Password pairs in `/roms/wifi.txt` (home Wi-Fi, mobile hotspot, etc.) and IndigOS auto-connects to whichever is in range. Each device generates its own unique SSH host keys saved to `/roms/config/ssh/`, eliminating SSH host-key warnings after future OS updates.
- **Major Stability Fixes:**
  - Fixed random pulsing RetroArch Quick Menu freeze by tightening analog stick startup calibration (`1750..2350`), adding 50ms hardware `EVIOCGABS` axis reconciliation + sleep/wake axis re-zeroing in `rg35xx-pad`, and setting `input_analog_deadzone = "0.25"`.
  - Fixed a RetroArch KMS/GBM fast-forward deadlock (`0002-drm-ctx-release-dropped-gbm-buffer.patch`) by releasing dropped GBM front buffers in `drm_ctx.c` so Mesa 26 Panfrost never exhausts its swapchain during fast-forward.

---

## Core Stack
- **Bootloader:** Mainline U-Boot 2026.01 + ARM Trusted Firmware v2.12.0 (LPDDR3 1.2V tuned, TF1 & TF2 support)
- **Kernel:** Mainline Linux 7.3.5 + open-source H700 patches
  - All 4 ARM Cortex-A53 cores up to 1.5 GHz (`schedutil`)
  - Open-source Mesa Panfrost GPU driver (OpenGL ES 3.1, direct KMS/DRM/GBM)
  - Full AXP717 PMIC support (live battery %, voltage, charging status, clean hardware power-off, power-key wake)
  - Hardware PWM backlight dimming on `PD28` (0-2499 smooth range)
  - Realtek `RTL8821CS` SDIO Wi-Fi module (loaded on demand)
  - 512 MB LZ4 zram swap + automatic FAT32 `fsck` on boot
- **Userspace:** Minimal Buildroot 2026.02.3 LTS (BusyBox + glibc + eudev, 512 MB ext4 rootfs)
- **Launcher & Daemon:** Custom C framebuffer launcher (`rg35xx-launcher`) + unified dual-analog gamepad / volume / PWM brightness / sleep & power daemon (`rg35xx-pad`)
- **RetroArch:** v1.22.2 with patched `udev_joypad.c` (`SYN_DROPPED` recovery) + patched `drm_ctx.c` (GBM fast-forward fix) + HTTPS Online Updater (`mbedTLS`)

## Included Emulators & Cores (18 Built-In + Standalone DraStic Slot)
- **NES / Famicom:** FCEUmm
- **SNES / SFC:** Snes9x
- **Sega Genesis / SMS / Game Gear / CD:** Genesis Plus GX
- **PC Engine / TurboGrafx-16 / CD:** Beetle PCE FAST *(HuCards need no BIOS; CD games need lowercase `syscard3.pce` in `/roms/system/`)*
- **GB / GBC:** Gambatte, SameBoy
- **GBA:** gpSP (fast-forward ready), mGBA, VBA-M
- **PS1:** SwanStation (Panfrost GLES3), PCSX-ReARMed (NEON, fast-forward ready)
- **N64:** ParaLLEl N64 (Rice @ 640x480), Mupen64Plus-Next
- **NDS:** melonDS, DeSmuME (+ built-in launcher & ROM picker for user-supplied standalone `aarch64` DraStic)
- **Dreamcast:** Flycast (Panfrost GLES3 + ARM64 dynarec)
- **PSP:** PPSSPP (built with FFmpeg for cutscenes + pre-tuned Mali-G31 preset)
- **GameCube (Experimental):** Dolphin libretro core (light/early/2D titles; heavy 3D games exceed the H700 hardware ceiling due to RAM/GPU limits)

---

## Controls & Hotkeys

| Context | Input | Action |
| :--- | :--- | :--- |
| **Launcher** | D-Pad / Left Stick | Navigate |
| **Launcher** | A / Start | Launch / Confirm |
| **Launcher** | Left / Right | Cycle Themes / Flip System Info Pages |
| **Launcher** | B | Back |
| **Global** | `Vol+` / `Vol-` | Speaker volume (persisted) |
| **Global** | `Menu + Vol+` / `Vol-` | Hardware PWM brightness (persisted) |
| **Global** | `Power` (quick tap) | Sleep / Wake (`s2idle`) |
| **Global** | `Power` (hold ~2.5s) | Clean Power Off (saves state + safe shutdown) |
| **Global** | `Menu + Select` (1.5s) | Force-quit frozen emulator |
| **RetroArch** | `Menu + X` | Quick Menu |
| **RetroArch** | `Menu + R1` / `L1` | Save State / Load State |
| **RetroArch** | `Menu + R2` | Toggle Fast-Forward |
| **RetroArch** | `Menu + Start` (x2) | Quit RetroArch |

---

## First-Time Setup (Prebuilt Image)
1. **Flash:** Write `indigos-rg35xx-pro-v1.1.img.gz` (from GitHub Releases) to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, Rufus, or `dd`.
2. **Expand `ROMS` Partition (Important!):** Partition 3 (`ROMS`, FAT32) ships at 64 MB to keep downloads small. Expand partition 3 to fill your SD card using GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility before copying games. *(Two-card setup: a FAT32 card in TF2 with partition 3 is automatically preferred if present.)*
3. **First Boot:** Automatically creates `/NES`, `/SNES`, `/Genesis`, `/PCE`, `/Dreamcast`, `/GB`, `/GBC`, `/GBA`, `/NDS`, `/PS1`, `/N64`, `/PSP`, `/GameCube`, `/system`, `/saves`, `/states`, and `/config` on `ROMS`.
4. **Add Your Own ROMs & BIOS:** Copy legally owned ROMs to their system folders and BIOS files to `/system` (Linux is case-sensitive - e.g., `syscard3.pce` for PC Engine CD, `scph5501.bin` for PS1, `gba_bios.bin` for GBA).
5. **Optional - Online Core Downloader:** Toggle Wi-Fi ON in the launcher, open **RetroArch -> Online Updater -> Update Core Info Files**, then open **Core Downloader** to browse 150+ ARM64 cores. *(Reminder: built-in 18 cores are locked; avoid untested 3D buildbot cores as they may be unstable!)*
6. **Optional - Standalone DraStic:** Drop your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Controls: Left Stick = stylus, `L3` press = tap bottom screen, `L2` = swap screens, `R2` = fast-forward.
7. **Optional - Multi-Network Wi-Fi & SSH/SFTP:** Edit `wifi.txt` in the root of `ROMS` with one or more `SSID` + `Password` pairs (blank lines and `#` comments ignored), then toggle **Wi-Fi & SSH/SFTP** in the launcher. Default root password: `rg35xx` (change anytime via `passwd`).
8. **Battery & Charging Tip:** Recharge with a standard **5V/2A** charger (avoid USB-C PD fast chargers). If a PD charger or deep discharge ever causes PMIC quirks, unplug the charger and tap **Reset** (or briefly reseat the battery connector), then charge with a 5V/2A block.

---

## Building From Source
Builds reproducibly inside a container using Podman (or Docker) and Buildroot `2026.02.3`:

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

Output image is generated at `output/images/sdcard.img`.

---

## Development Note (AI-Assisted Project)
This project was built as a hands-on Linux OS learning project with AI coding assistance for Buildroot integration, C utilities (`rg35xx-launcher`, `rg35xx-pad`), device tree tuning, and debugging. Every component, driver fix, and feature was tested and verified directly on real Anbernic RG35XX Pro hardware.

## Credits
Built on the shoulders of the open-source Linux handheld community - huge thanks to **ROCKNIX**, **Mainline Linux**, **U-Boot**, **ARM Trusted Firmware**, **Buildroot**, **Mesa Panfrost**, and **RetroArch / libretro** contributors.

## Legal Disclaimer & No Warranty
This software, build tree, and any release images are provided **"AS IS"**, without warranty of any kind, express or implied. By downloading, building, flashing, or running this OS, you accept full responsibility for any risk, including bricked hardware, charging/battery issues, SD card corruption, or data/save loss. Always back up your SD card and saves first.

No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are solely responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
