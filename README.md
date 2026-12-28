# IndigOS (v1.2) - Anbernic RG35XX Pro (AI-Assisted Project)

**IndigOS** is a minimal, fast-booting (~5 second) custom Linux OS built from scratch for the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3 RAM, Mali-G31).

Boots through a customizable 640x480 graphical boot splash with a live progress bar straight into a lightweight framebuffer launcher with a built-in Game Browser, Favorites, Per-Game Core Picker, Quick-Resume Switcher, clean RetroArch (Ozone UI), **18 pre-tuned libretro cores**, live accent themes, optional Online Core Downloader, and optional standalone DraStic support - no heavy desktop environments, no bloat, and zero background Wi-Fi drain.

---

## Screenshots (Captured Directly from RG35XX Pro 640x480 Hardware)

| Boot Splash + Live Progress Bar (`Retro Pixel`) | Main Launcher (`#4B0082` Indigo + Live RAM) |
| :---: | :---: |
| ![IndigOS Boot Splash](screenshots/07-boot-splash.png) | ![IndigOS Main Launcher](screenshots/01-indigos-launcher.png) |

| Built-In Game Browser & Favorites | v1.2 Settings, CPU Profiles & Tools |
| :---: | :---: |
| ![IndigOS Game Browser](screenshots/09-browse-games.png) | ![IndigOS Settings v1.2](screenshots/08-settings-v12.png) |

| Customizable Date & Time (RTC + Optional Wi-Fi Sync) | Scrollable Installed Cores (`Ocean Blue`) |
| :---: | :---: |
| ![IndigOS Custom RTC](screenshots/10-custom-rtc.png) | ![IndigOS Installed Cores](screenshots/06-installed-cores.png) |

---

## What's New in v1.2
- **5 Built-In 640x480 Boot Splashes + Custom User Splash + Live Boot Progress Bar (`rg35xx-splash`):**
  - Renders directly to `/dev/fb0` with a theme-matched gradient progress bar and real live boot stages (`15%` Mounting ROMS -> `40%` Configs -> `65%` 512 MB zram -> `80%` Audio -> `90%` Gamepad -> `100%` Starting IndigOS).
  - Ships with **5 built-in splashes** (**Retro Pixel** stock default, **Minimal Glow**, **Dystopian Neon**, **Retro Console**, **Cosmic Prism**) plus **Custom** support: rename any photo to lowercase **`boot.jpg`** (or **`boot.png`**), place it in **`/roms/config/`**, select **Custom** in **Settings -> Boot Splash**, and press **`A`** for an instant fullscreen preview!
  - Caches your chosen splash & accent theme on rootfs so even pre-`/roms` boot checks show your custom theme. Missing or invalid custom images safely fall back to the stock splash.
- **Built-In Minimal Game Browser + Favorites + Per-Game Core Picker:**
  - Automatically scans your non-empty ROM folders with live game counts and puts **`* Favorites`** right at the top.
  - **`A`** launches straight into your game (using the default or your saved per-game core), **`X`** opens the **Core Picker** (switch between `gpSP`/`mGBA`/`VBA-M` on GBA, `SwanStation`/`PCSX-ReARMed` on PS1, `ParaLLEl N64`/`Mupen64Plus-Next` on N64, `DraStic`/`melonDS`/`DeSmuME` on NDS, or *"Browse All Installed Cores..."* for downloaded cores!), **`Y`** toggles Favorites (`/roms/config/favorites.txt`), and **`L1 / R1`** jumps full pages.
  - Moved **System Info** and **Button & Stick Tester** neatly into **Settings, Themes & System**, keeping the main menu to 8 clean, uncluttered items.
- **Quick-Resume Switcher (Last 5 Games) + Centered Loading Screen:**
  - Use **Left / Right** on the **Resume** row right from the main menu to cycle your last 5 played games (RetroArch + DraStic) and press **`A`** to jump straight back in.
- **Safe CPU Power Profiles (`Battery Saver` / `Balanced` / `Performance`):**
  - Switch live inside **Settings, Themes & System** (persisted to `/roms/config/cpu_profile` and restored at boot):
    - **Battery Saver (`1.00 GHz max`):** Smooth `schedutil` capped at 1008 MHz for max battery life in 8-bit/16-bit/GBA.
    - **Balanced (`1.42 GHz`, Default):** Auto-scaling `schedutil` (480 MHz - 1416 MHz).
    - **Performance (`1.51 GHz Turbo`):** Unlocks Linux `cpufreq/boost = 1` + `performance` governor for demanding PS1 fast-forward, N64, Dreamcast, and PSP.
- **One-Click Save & Config Backup Tool (`Backup Saves & Configs`):**
  - Compresses `/roms/saves`, `/roms/states`, `/roms/config`, `/roms/playlists`, and `/roms/wifi.txt` into a dated archive inside `/roms/backups/indigos-backup-YYYYMMDD-HHMMSS.tar.gz` and syncs safely to disk. Non-destructive and easy to restore before OS upgrades or SD swaps.
- **Customizable Date & Time (RTC) + Optional Wi-Fi SNTP Sync:**
  - Edit **Year / Month / Day / Hour / Minute / Wi-Fi UTC Offset** directly on the handheld with D-Pad and save straight to Linux + the H700 battery-backed hardware RTC (`hwclock -w`) + fallback `/roms/config/saved_time`.
  - Press **`X`** anytime while Wi-Fi is on to snap back to real internet time via built-in SNTP (`pool.ntp.org`) using your UTC offset. Connecting to Wi-Fi **never** auto-overwrites manual/custom dates!
- **Built-In 2-Page Controls & Custom Splash Guide:**
  - Quick on-device hotkey cheat sheet (Page 1) and custom `boot.jpg` instructions + disclaimer (Page 2) right inside **Settings, Themes & System**.
- **Polish & Bug Fixes Included Since v1.1:**
  - **RetroArch Widget Sizing & Translucency Polish (`0003-gfx-widgets-handheld-sizing-and-translucency.patch`):** Shrunk the top-right Live RAM badge (`25.0f`) to sit neatly inside GBA's top black bar, enlarged bottom-left toast notifications (`25.0f`) for crisp readability, and made widget backdrops ~20-28% more translucent.
  - **Cold-Boot RetroArch Gamepad Fix (`S92rg35xx-pad`):** Added `udevadm trigger` + `udevadm settle` after the virtual gamepad registers so RetroArch always detects controls reliably on cold boots after sitting powered off.
  - Still just **`129 MB`** compressed (`indigos-rg35xx-pro-v1.2.img.gz`)!

---

## Core Stack
- **Bootloader:** Mainline U-Boot 2026.01 + ARM Trusted Firmware v2.12.0 (LPDDR3 1.2V tuned, TF1 & TF2 support)
- **Kernel:** Mainline Linux 7.3.5 + open-source H700 patches
  - All 4 ARM Cortex-A53 cores up to 1.512 GHz (`Battery Saver` / `Balanced` / `Performance Turbo`)
  - Open-source Mesa Panfrost GPU driver (OpenGL ES 3.1, direct KMS/DRM/GBM)
  - Full AXP717 PMIC support (live battery %, voltage, charging status, clean hardware power-off, power-key wake)
  - Hardware PWM backlight dimming on `PD28` (0-2499 smooth range)
  - Realtek `RTL8821CS` SDIO Wi-Fi module (loaded on demand)
  - 512 MB LZ4 zram swap + automatic FAT32 `fsck` on boot
- **Userspace:** Minimal Buildroot 2026.02.3 LTS (BusyBox + glibc + eudev, 512 MB ext4 rootfs)
- **Launcher, Splash & Daemon:** Custom C framebuffer launcher (`rg35xx-launcher`), zero-dependency `/dev/fb0` boot splash & progress bar renderer (`rg35xx-splash`), and unified dual-analog gamepad / volume / PWM brightness / sleep & power daemon (`rg35xx-pad`)
- **RetroArch:** v1.22.2 with patched `udev_joypad.c` (`SYN_DROPPED` recovery) + patched `drm_ctx.c` (GBM fast-forward fix) + patched `gfx_widgets.c` (640x480 handheld sizing & translucency) + HTTPS Online Updater (`mbedTLS`)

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

> **Warning on Downloaded 3D Cores:** All 18 built-in IndigOS cores are locked (`.lck`) so *"Update Installed Cores"* will not overwrite our custom Mali-G31 builds. Generic 3D cores downloaded from the Online Updater are untested on the H700/Mali-G31 and may be unstable or crash - use the Core Downloader primarily for extra 2D/retro systems.

---

## Controls & Hotkeys

| Context | Input | Action |
| :--- | :--- | :--- |
| **Launcher** | D-Pad / Left Stick | Navigate |
| **Launcher** | A / Start | Launch / Confirm / Preview Splash |
| **Launcher** | Left / Right | Cycle Resume (Last 5) / Themes / Splashes / CPU Profile / Pages |
| **Launcher** | B | Back |
| **Game Browser** | `A` / `X` / `Y` | Launch Game / Pick Core / Toggle Favorite (`*`) |
| **Game Browser** | `L1` / `R1` | Jump Page Up / Down |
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
1. **Flash:** Write `indigos-rg35xx-pro-v1.2.img.gz` (from GitHub Releases) to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, Rufus, or `dd`.
2. **Expand `ROMS` Partition (Important!):** Partition 3 (`ROMS`, FAT32) ships at 64 MB to keep downloads small. Expand partition 3 to fill your SD card using GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility before copying games. *(Two-card setup: a FAT32 card in TF2 with partition 3 is automatically preferred if present.)*
3. **First Boot:** Automatically creates `/NES`, `/SNES`, `/Genesis`, `/PCE`, `/Dreamcast`, `/GB`, `/GBC`, `/GBA`, `/NDS`, `/PS1`, `/N64`, `/PSP`, `/GameCube`, `/system`, `/saves`, `/states`, `/config`, and `/backups` on `ROMS`.
4. **Add Your Own ROMs & BIOS:** Copy legally owned ROMs to their system folders and BIOS files to `/system` (Linux is case-sensitive - e.g., `syscard3.pce` for PC Engine CD, `scph5501.bin` for PS1, `gba_bios.bin` for GBA).
5. **Optional - Custom Boot Splash:** Rename your photo (`640x480` 4:3 recommended, standard JPG/PNG under ~2 MB) to lowercase `boot.jpg` or `boot.png`, copy it to `/roms/config/boot.jpg`, then select **Custom** under **Settings, Themes & System -> Boot Splash** (press `A` to preview!). Keep the bottom ~80 px simple so the live loading bar remains clearly legible. Missing or corrupt files safely fall back to the stock splash.
6. **Optional - Online Core Downloader:** Toggle Wi-Fi ON in the launcher, open **RetroArch -> Online Updater -> Update Core Info Files**, then open **Core Downloader** to browse 150+ ARM64 cores.
7. **Optional - Standalone DraStic:** Drop your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Controls: Left Stick = stylus, `L3` press = tap bottom screen, `L2` = swap screens, `R2` = fast-forward.
8. **Optional - Multi-Network Wi-Fi & SSH/SFTP:** Edit `wifi.txt` in the root of `ROMS` with one or more `SSID` + `Password` pairs (blank lines and `#` comments ignored), then toggle **Wi-Fi & SSH/SFTP** in the launcher. Default root password: `rg35xx` (change anytime via `passwd`).
9. **Battery & Charging Tip:** Recharge with a standard **5V/2A** charger (avoid USB-C PD fast chargers). If a PD charger or deep discharge ever causes PMIC quirks, unplug the charger and tap **Reset** (or briefly reseat the battery connector), then charge with a 5V/2A block.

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
This project was built as a hands-on Linux OS learning project with AI coding assistance for Buildroot integration, C utilities (`rg35xx-launcher`, `rg35xx-pad`, `rg35xx-splash`), device tree tuning, and debugging. Every component, driver fix, and feature was tested and verified directly on real Anbernic RG35XX Pro hardware.

## Credits
Built on the shoulders of the open-source Linux handheld community - huge thanks to **ROCKNIX**, **Mainline Linux**, **U-Boot**, **ARM Trusted Firmware**, **Buildroot**, **Mesa Panfrost**, **stb_image**, and **RetroArch / libretro** contributors.

## Legal Disclaimer & No Warranty
This software, build tree, and any release images are provided **"AS IS"**, without warranty of any kind, express or implied. By downloading, building, flashing, or running this OS (including optional custom boot splash images or extra downloaded cores), you accept full responsibility for any risk, including bricked hardware, charging/battery issues, SD card corruption, or data/save loss. Always back up your SD card and saves first.

No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are solely responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
