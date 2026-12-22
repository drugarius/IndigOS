# IndigOS (v1.0.5) - Anbernic RG35XX Pro (AI-Assisted Project)

**IndigOS** is a minimal, fast-booting (~5 second) custom Linux OS built from scratch for the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3 RAM, Mali-G31).

Boots straight into a lightweight custom framebuffer launcher with clean RetroArch (Ozone UI) and optional standalone DraStic support - no heavy desktop environments, no bloat, and zero background Wi-Fi drain.

---

## Screenshots

| Main Launcher (`#4B0082` Indigo) | Loading Screen |
| :---: | :---: |
| ![IndigOS Main Launcher](screenshots/01-indigos-launcher.png) | ![IndigOS Loading Screen](screenshots/02-loading-smiley.png) |

| System Info (~60 MB RAM Used) | Live Button & Stick Tester |
| :---: | :---: |
| ![IndigOS System Info](screenshots/03-sysinfo.png) | ![IndigOS Input Tester](screenshots/04-tester.png) |

---

## Core Stack
- **Bootloader:** Mainline U-Boot 2026.01 + ARM Trusted Firmware v2.12.0 (LPDDR3 1.2V tuned, TF1 & TF2 support)
- **Kernel:** Mainline Linux 7.3.5 + open-source H700 patches
  - All 4 ARM Cortex-A53 cores up to 1.5 GHz (`schedutil`)
  - Open-source Mesa Panfrost GPU driver (OpenGL ES 3.1, direct KMS/DRM/GBM)
  - Full AXP717 PMIC support (live battery %, charging status, clean hardware power-off, power-key wake)
  - Hardware PWM backlight dimming on `PD28` (0-2499 smooth range)
  - Realtek `RTL8821CS` SDIO Wi-Fi module (loaded on demand)
  - 512 MB LZ4 zram swap + automatic FAT32 `fsck` on boot
- **Userspace:** Minimal Buildroot 2026.02.3 LTS (BusyBox + glibc + eudev, 512 MB ext4 rootfs)
- **Launcher & Daemon:** Custom C framebuffer launcher (`rg35xx-launcher`) + unified dual-analog gamepad / volume / PWM brightness / sleep & power daemon (`rg35xx-pad`)
- **RetroArch:** v1.22.2 with patched `udev_joypad.c` (`SYN_DROPPED` recovery so stuck buttons/hotkeys never occur)

## Included Emulators & Cores
- **GB / GBC:** Gambatte, SameBoy
- **GBA:** gpSP (fast-forward ready), mGBA, VBA-M
- **PS1:** SwanStation (Panfrost GLES3), PCSX-ReARMed (NEON)
- **N64:** ParaLLEl N64 (Rice @ 640x480), Mupen64Plus-Next
- **NDS:** melonDS, DeSmuME (+ built-in launcher & ROM picker for user-supplied standalone `aarch64` DraStic)
- **PSP:** PPSSPP (built with FFmpeg for cutscenes + pre-tuned Mali-G31 preset)
- **GameCube (Experimental):** Dolphin libretro core (light/early/2D titles; heavy 3D games exceed the H700 hardware ceiling due to RAM/GPU limits)

## Highlights
- **Instant "Resume Last Game":** Item #2 in the launcher shows your most recently played RetroArch (or DraStic) game by name and jumps straight back in - paired with auto-save on exit and auto-load on launch for Switch-like resume with 0% standby drain.
- **Hardware PWM Brightness & Volume Persistence:** Smooth 5% brightness steps (`Menu + Vol+ / Vol-`) and speaker volume (`Vol+ / Vol-`) with debounced white-on-black RetroArch OSD bars, both remembered across reboots.
- **Phone-Style Power Button:**
  - **Quick tap (< 1.5s):** Instant `s2idle` sleep (cuts LCD, backlight, audio amp, Wi-Fi, and green LED); tap again to wake.
  - **Hold (~2.5s):** Cleanly exits RetroArch (saving SRAM + auto-save state), mutes audio, unmounts `/roms`, and powers completely off.
- **On-Demand Wi-Fi + SSH/SFTP:** Off at boot (0 RAM/battery overhead); toggle ON/OFF in the launcher with a live green `[ON]` / red `[OFF]` badge.
- **Force-Quit Panic Hotkey:** Hold `Menu + Select` for 1.5s from anywhere to kill a hung emulator and return to the launcher.

---

## Controls & Hotkeys

| Context | Input | Action |
| :--- | :--- | :--- |
| **Launcher** | D-Pad / Left Stick | Navigate |
| **Launcher** | A / Start | Launch / Confirm |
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
1. **Flash:** Write `indigos-rg35xx-pro-v1.0.5.img.gz` (from GitHub Releases) to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, Rufus, or `dd`.
2. **Expand `ROMS` Partition (Important!):** Partition 3 (`ROMS`, FAT32) ships at 64 MB to keep downloads small. Expand partition 3 to fill your SD card using GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility before copying games. *(Two-card setup: a FAT32 card in TF2 with partition 3 is automatically preferred if present.)*
3. **First Boot:** Automatically creates `/GB`, `/GBC`, `/GBA`, `/NDS`, `/PS1`, `/N64`, `/PSP`, `/GameCube`, `/system`, `/saves`, `/states`, and `/config` on `ROMS`.
4. **Add Your Own ROMs & BIOS:** Copy legally owned ROMs to their system folders and BIOS files to `/system`.
5. **Optional - Standalone DraStic:** Drop your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Controls: Left Stick = stylus, `L3` press = tap bottom screen, `L2` = swap screens, `R2` = fast-forward.
6. **Optional - Wi-Fi & SSH/SFTP:** Edit `wifi.txt` in the root of `ROMS` (Line 1 = SSID, Line 2 = Password), then toggle **Wi-Fi & SSH/SFTP** in the launcher. Default root password: `rg35xx` (change anytime via `passwd`).
7. **Battery & Charging Tip:** Recharge with a standard **5V/2A** charger (avoid USB-C PD fast chargers). If a PD charger or deep discharge ever causes PMIC quirks, unplug the charger and tap **Reset** (or briefly reseat the battery connector), then charge with a 5V/2A block.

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
