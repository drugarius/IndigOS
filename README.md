<div align="center">

# IndigOS v2.1 — Anbernic RG35XX PRO 🎮✨

**Fast, lightweight, and built from scratch to just play games — now in Lite & PortMaster Editions.**

[![Device](https://img.shields.io/badge/Device-RG35XX%20PRO-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Version](https://img.shields.io/badge/Release-v2.1-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Lite](https://img.shields.io/badge/Lite-102%20MB-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![PortMaster](https://img.shields.io/badge/PortMaster-120%20MB-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Boot](https://img.shields.io/badge/Boot%20Time-~5%20sec-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Cores](https://img.shields.io/badge/Built--In%20Cores-18-8B5CF6?style=for-the-badge&labelColor=4B0082)](#included-systems)

[Choose Your Edition](#choose-your-edition) · [What's New](#whats-new-in-v21) · [Screenshots](#screenshots) · [Systems](#included-systems) · [Controls](#controls--hotkeys) · [Quick Start](#quick-start-setup) · [Technical Docs](TECHNICAL.md)

</div>

---

Welcome to **IndigOS v2.1** — a minimal, AI-assisted custom Linux OS made for the Anbernic RG35XX PRO. It boots in about 5 seconds straight into a clean graphical launcher and RetroArch, with no heavy frontends, no bloat, and no endless setup menus. Flash it, add your games, and play.

---

## Choose Your Edition

Both editions share the exact same ~5-second boot, 640x480 graphical launcher, 6 synced themes, 18 locked RetroArch cores, and hardware fixes — just pick whether you also want native PC ports via PortMaster:

| Edition | Download | Best For |
| :--- | :---: | :--- |
| **IndigOS v2.1 Lite** (`indigos-rg35xx-pro-v2.1-lite.img.gz`) | **102 MB** | Pure retro emulation — smallest, cleanest, zero extra runtimes |
| **IndigOS v2.1 PortMaster** (`indigos-rg35xx-pro-v2.1-portmaster.img.gz`) | **120 MB** | Everything in Lite **+** full native `aarch64` PortMaster support (Stardew Valley, Morrowind/OpenMW, indie PC ports) with 1-click official PortMaster installer |

---

## What's New in v2.1

- **Dual-Edition Release (Lite + PortMaster Edition)**
  - **IndigOS v2.1 PortMaster Edition** adds the full native `aarch64` PortMaster runtime (`bash`, `python3`, `SDL2_image`/`mixer`/`ttf`, `OpenAL`, `speex`, `fontconfig`, `squashfs`, `curl`, `rsync`, `util-linux`) plus custom IndigOS KMSDRM, GL4ES dual-card, and controller hooks — tested live with **Stardew Valley** and **Morrowind (OpenMW)**.
  - Includes a built-in **1-click official PortMaster installer** right inside `Browse Games -> PortMaster & Ports` (turn Wi-Fi on, press `A`, and it fetches the latest official PortMaster release directly from GitHub!).
  - **IndigOS v2.1 Lite** stays 100% pure — `PortMaster & Ports` automatically stays hidden when no port scripts are present.
- **Right Analog Stick Fix (All Games & Emulators)**
  - Fixed two bugs in `rg35xx-pad`: Right Stick Left/Right was previously dropped on negative hardware ADC values, and Right Stick Up/Down was inverted. Both analog sticks now track accurately across N64, PS1, PSP, DraStic, and PortMaster!
- **62 MB Smaller Across Both Editions (LLVM-Free Mesa Panfrost)**
  - Rebuilt Mesa 26.0.1 Panfrost with `-Dllvm=disabled` (Panfrost only needs host shader tools at build time, zero target `libLLVM`!). That shrinks **IndigOS Lite** from `129 MB` down to **`102 MB`**, fits **PortMaster Edition** into **`120 MB`**, and eliminates `libLLVM` symbol crashes in Mono/PC ports.
- **Clean System Identity & Mount Polish**
  - `/etc/os-release` identifies cleanly as `IndigOS 2.1`, `/etc/fstab` targets `/dev/mmcblk0p2`, and rootfs mounts `rw` cleanly out of the box.

> [!IMPORTANT]
> **Psst... hidden Easter eggs!** 👀  
> There are **5 original secret games** tucked away inside IndigOS. No spoilers or screenshots here — open `Browse Games -> IndigOS Games` to read the riddles and start the scavenger hunt. Stuck on one? Clicking a locked riddle lets you ask for an easier hint.

---

## Screenshots

| Boot Splash & Loading Bar | IndigOS Home Launcher |
| :---: | :---: |
| ![IndigOS Boot Splash](screenshots/01-v2-boot-splash.png) | ![IndigOS Home Launcher](screenshots/02-v2-home.png) |

| Browse Games & Color Console Tags | Settings, Themes & Quick-Resume |
| :---: | :---: |
| ![IndigOS Game Browser](screenshots/03-v2-browse.png) | ![IndigOS Settings](screenshots/04-v2-settings.png) |

| First-Boot Welcome Card | Built-In Controls & Hotkeys Guide |
| :---: | :---: |
| ![IndigOS Welcome Card](screenshots/05-v2-welcome.png) | ![IndigOS Controls Guide](screenshots/06-v2-guide.png) |

---

## Core Highlights (Included in Both Editions)

- **Full 640x480 graphical UI** across Home, Browse Games, Settings, System Info, Clock, Backups, Controls Guide, Wi-Fi Manager, Input Tester, and Power Options.
- **6 synced themes** (Indigo, Crimson, Emerald, Amber Gold, Ocean Blue, Monochrome) that update both the launcher and RetroArch's pitch-black neon theme together.
- **Live text size** (`Compact` / `Standard` / `Large`), **12h/24h clock** (`Y` in Date & Time), and theme-matched Volume & Brightness pop-up sliders on any screen.
- **Color-coded Game Browser** with Favorites (`Y`), Per-Game Core Picker (`X`), **Surprise Me!** random picker (`SELECT`), and last-5 Quick-Resume on Home.
- **Pick-up-and-play options:** Optional **Boot to Last Game** and **Auto Save & Load State** in Settings (hold `B` during boot to skip to Home anytime).
- **5 built-in boot splashes** with a live loading bar, plus custom `boot.jpg` / `boot.png` support and corrected `X`/`Y` hardware button mapping.

---

## Included Systems

| System | Built-In Emulator(s) | Notes |
| :--- | :--- | :--- |
| **Game Boy Advance** | gpSP, mGBA, VBA-M | gpSP pre-tuned for smooth fast-forward |
| **Game Boy / Color** | Gambatte, SameBoy | Ready out of the box |
| **Nintendo DS** | melonDS, DeSmuME | Plus a menu slot for your own `aarch64` standalone DraStic |
| **PlayStation 1** | SwanStation, PCSX-ReARMed | Sharp 3D or fast lightweight mode |
| **Nintendo 64** | ParaLLEl N64, Mupen64Plus-Next | Pre-tuned 640x480 presets |
| **NES & SNES** | FCEUmm, Snes9x | Ready out of the box |
| **Sega Genesis / GG / CD** | Genesis Plus GX | Covers Master System, Genesis, Game Gear, and Sega CD |
| **PC Engine / TG-16 / CD** | Beetle PCE FAST | CD games need lowercase `syscard3.pce` in `/roms/system/` |
| **Dreamcast & PSP** | Flycast, PPSSPP | Tuned presets included |
| **GameCube** | Dolphin (Experimental) | Best for light/2D games; heavy 3D pushes past this hardware |
| **PortMaster & Ports** | Official PortMaster *(PortMaster Edition)* | Native `aarch64` ports (Stardew Valley, Morrowind/OpenMW, etc.) |

> [!NOTE]
> **Want more classic systems?** All 18 built-in cores are locked so RetroArch updates won't overwrite them. You can turn Wi-Fi on and grab extra 2D cores (Atari, Arcade, WonderSwan, Neo Geo Pocket, etc.) in RetroArch's `Online Updater -> Core Downloader` — just skip untested 3D cores since they can crash on this chip.

---

## Controls & Hotkeys

| Where | Buttons | Action |
| :--- | :--- | :--- |
| **Menus** | D-Pad / Left Stick · `A` · `B` | Move · Open / Preview · Back |
| **Menus** | `Left` / `Right` | Flip Last 5 Games, Themes, Splashes, Settings, or Pages |
| **Game Browser** | `A` · `X` · `Y` · `SELECT` | Play · Pick Core · Favorite · Surprise Me! |
| **Game Browser** | `L1` / `R1` | Jump Page Up / Down |
| **Anywhere** | `Vol +/-` · `Menu + Vol +/-` | Volume · Screen Brightness (saved automatically) |
| **Anywhere** | `Power` tap · `Power` hold 2.5s | Sleep / Wake · Safe Power Off |
| **Anywhere** | `Menu + Select` (hold 1.5s) | Force-Quit a Frozen Game |
| **In-Game** | `Menu + X` · `Menu + Start` (x2) | RetroArch Quick Menu · Quit to IndigOS |
| **In-Game** | `Menu + R1` · `Menu + L1` · `Menu + R2` | Save State · Load State · Fast-Forward |

---

## Quick Start Setup

1. **Download & Flash** — Grab either `indigos-rg35xx-pro-v2.1-lite.img.gz` (**102 MB**) or `indigos-rg35xx-pro-v2.1-portmaster.img.gz` (**120 MB**) from [Releases](../../releases) and flash it to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, or Rufus.
2. **Expand `ROMS`** — To keep the download small, partition 3 (`ROMS`, FAT32) starts at 64 MB. Expand it with your favorite partitioning tool (GParted/Disks on Linux, DiskGenius/MiniTool on Windows, or Disk Utility on Mac). Using a second FAT32 SD card in TF2? IndigOS picks it up automatically.
3. **Boot Once & Add Games** — Power on once so IndigOS creates all your folders (`/GBA`, `/PS1`, `/SNES`, `/system`, `/saves`, `/backups`, etc.), then copy your legally owned ROMs and any needed BIOS files into `/system` (exact lowercase names like `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`).
4. **Optional — Setting up PortMaster *(PortMaster Edition)*** — Add your Wi-Fi to `/roms/wifi.txt`, toggle Wi-Fi ON from Home, open `Browse Games -> PortMaster & Ports`, and select **`Install_PortMaster`**! It downloads the official PortMaster release and wires up all IndigOS controller/Panfrost hooks automatically.

> [!TIP]
> **Charging Tip:** Use a standard **5V/2A** charger and avoid high-wattage USB-C PD fast chargers. If a drained battery ever acts quirky on a PD brick, unplug it, tap Reset, and charge with a 5V/2A block.

<details>
<summary><b>Built-In Extras (Custom Boot Splash, Wi-Fi / SSH, Backups, Custom Clock, DraStic)</b></summary>

- **Custom Boot Splash**
  - Rename any photo (`640x480` looks sharpest, keep under ~2 MB) to lowercase `boot.jpg` or `boot.png` and place it in `/roms/config/`.
  - Pick Custom in `Settings -> Boot Splash` and press `A` to preview. Keep the bottom ~80 px simple so the loading bar stays easy to read (missing or invalid files safely fall back to stock).
- **Wi-Fi & Wireless Transfers (SSH / SFTP)**
  - Put your Wi-Fi Name on line 1 and Password on line 2 of `wifi.txt` on `ROMS`, then toggle Wi-Fi & SSH/SFTP ON from Home.
  - Connect to `root@<IP>` (password: `rg35xx`) to drop games straight into `/roms/`. Wi-Fi stays off whenever you aren't using it.
- **One-Click Backups**
  - Back up your saves, save states, favorites, and configs into `/roms/backups/` anytime from Settings before upgrading or swapping cards.
- **Custom Clock (Time-Travel Friendly)**
  - Set any date/time in `Settings -> Date & Time` (press `Y` for 12h/24h). Turning Wi-Fi on never overwrites your clock unless you press `X` to sync internet time.
- **Optional Standalone DraStic (NDS)**
  - Copy your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Left Stick moves the stylus, `L3` taps, `L2` swaps screens, `R2` fast-forwards.

</details>

<details>
<summary><b>Building From Source & Technical Docs</b></summary>

Everything needed to compile either edition of IndigOS yourself is in this repo (runs cleanly in Podman or Docker):

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .

# Build IndigOS Lite:
./build.sh rg35xx_pro_defconfig
./build.sh

# Or build IndigOS PortMaster Edition:
./build.sh rg35xx_pro_portmaster_defconfig
./build.sh
```

See **[TECHNICAL.md](TECHNICAL.md)** for the full kernel, GPU, Device Tree, patch, and Buildroot reference.

</details>

---

## Troubleshooting, Hardware Quirks & Need Help?

> [!NOTE]
> **Something acting weird, crashing randomly, or not booting right? Please reach out with your logs!**  
> Open an issue in [GitHub Issues](../../issues) and attach your `/roms/boot.log`, `/roms/launcher.log`, or `/roms/portmaster.log` (if using PortMaster).  
>
> Budget handheld hardware can have surprising unit-to-unit quirks — on my own personal RG35XX PRO, random crashes and file corruption turned out to be a physically defective 8 MB block inside the RAM chip, which we were able to map and permanently fence off in the Linux Device Tree! If your device has a weird hardware or software snag, share your logs and I'm happy to help troubleshoot or put together a patch for you.

---

## About, Credits & Disclaimer

IndigOS started as a personal learning project to figure out how Linux handheld OSes are built from scratch — using AI coding assistance along the way to help write the custom C apps, untangle configs, and track down hardware bugs. Every feature, button fix, and release image is tested directly on my own Anbernic RG35XX PRO.

**Credits:** Huge thanks to ROCKNIX, PortMaster, Linux, U-Boot, ARM Trusted Firmware, Buildroot, Mesa Panfrost, stb_image & stb_truetype, and RetroArch / libretro.

**Legal Disclaimer & No Warranty:** IndigOS, its source tree, and any release images are provided "AS IS" without warranty of any kind. Flashing or running custom firmware (including custom boot splashes, PortMaster ports, or extra downloaded cores) is done at your own risk — always back up your SD card and saves first. No game ROMs, console BIOS/firmware files, commercial PC game files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
