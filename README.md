<div align="center">

# IndigOS v2.0 — Anbernic RG35XX PRO 🎮✨

**Fast, lightweight, and built from scratch to just play games.**

[![Device](https://img.shields.io/badge/Device-RG35XX%20PRO-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Version](https://img.shields.io/badge/Release-v2.0-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Download](https://img.shields.io/badge/Download-129%20MB-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Boot](https://img.shields.io/badge/Boot%20Time-~5%20sec-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Cores](https://img.shields.io/badge/Built--In%20Cores-18-8B5CF6?style=for-the-badge&labelColor=4B0082)](#included-systems)

[What's New](#whats-new-in-v20) · [Screenshots](#screenshots) · [Systems](#included-systems) · [Controls](#controls--hotkeys) · [Quick Start](#quick-start-setup) · [Technical Docs](TECHNICAL.md)

</div>

---

Welcome to **IndigOS v2.0** — a minimal, AI-assisted custom Linux OS made for the Anbernic RG35XX PRO. It boots in about 5 seconds straight into a clean graphical launcher and RetroArch, with no heavy frontends, no bloat, and no endless setup menus. Flash it, add your games, and play.

---

## Screenshots

| Boot Splash & Loading Bar | IndigOS v2.0 Home Launcher |
| :---: | :---: |
| ![IndigOS Boot Splash](screenshots/01-v2-boot-splash.png) | ![IndigOS v2.0 Home Launcher](screenshots/02-v2-home.png) |

| Browse Games & Color Console Tags | Settings, Themes & Quick-Resume |
| :---: | :---: |
| ![IndigOS Game Browser](screenshots/03-v2-browse.png) | ![IndigOS Settings](screenshots/04-v2-settings.png) |

| First-Boot Welcome Card | Built-In Controls & Hotkeys Guide |
| :---: | :---: |
| ![IndigOS Welcome Card](screenshots/05-v2-welcome.png) | ![IndigOS Controls Guide](screenshots/06-v2-guide.png) |

---

## What's New in v2.0

A full visual redesign and quality-of-life upgrade, still packed into a **129 MB** download:

- **Full graphical UI across every screen**
  - Replaced all text menus with a crisp 640x480 interface on Home, Browse Games, Settings, System Info, Clock, Backups, Controls Guide, Wi-Fi Manager, Input Tester, and Power Options.
  - Added a one-time Welcome to IndigOS v2.0 card on fresh flashes with scrollable quick tips.
- **6 synced themes for Launcher and RetroArch**
  - Pick Indigo (default), Crimson, Emerald, Amber Gold, Ocean Blue, or Monochrome in Settings.
  - Switching colors updates the launcher live and automatically sets RetroArch to a matching pitch-black neon theme.
- **Live text size, 12h/24h clock, and pop-up sliders**
  - Switch between Compact, Standard, and Large text live in Settings, and toggle 12-hour or 24-hour time with `Y` inside Date & Time.
  - Adjusting volume (`Vol +/-`) or screen brightness (`Menu + Vol +/-`) brings up a theme-matched slider bar on any screen.
- **Color-coded Game Browser + Surprise Me!**
  - Clean color tags for every system, Favorites (`Y`), and a Per-Game Core Picker (`X`) that remembers your choice.
  - Can't decide what to play? Hit **Surprise Me!** (or press `SELECT` inside any console folder) to roll a random game.
- **Pick-up-and-play quick resume**
  - Flip through your last 5 games right from Home with Left/Right.
  - Enable **Boot to Last Game** and **Auto Save & Load State** in Settings to jump straight back into your game on power-on (hold `B` during boot to skip to Home anytime).
- **Custom boot splashes + hardware X/Y button fix**
  - Choose from 5 built-in boot splashes with a live loading bar, or add your own photo as `boot.jpg`.
  - Combined Reboot and Power Off into one clean Power pop-up, and fixed the swapped X and Y buttons across the whole OS (Launcher, Button Tester, RetroArch `MENU + X`, and DraStic).

> [!IMPORTANT]
> **Psst... hidden Easter eggs!** 👀  
> There are **5 original secret games** tucked away inside IndigOS v2.0. No spoilers or screenshots here — open `Browse Games -> IndigOS Games` to read the riddles and start the scavenger hunt. Stuck on one? Clicking a locked riddle lets you ask for an easier hint.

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

1. **Download & Flash** — Grab `indigos-rg35xx-pro-v2.0.img.gz` from [Releases](../../releases) and flash it to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, or Rufus.
2. **Expand `ROMS`** — To keep the download small (129 MB), partition 3 (`ROMS`, FAT32) starts at 64 MB. Expand it with your favorite partitioning tool — any of them will do the job (like GParted or Disks on Linux, DiskGenius or MiniTool on Windows, or Disk Utility on Mac). Using a second FAT32 SD card in TF2? IndigOS picks it up automatically.
3. **Boot Once & Add Games** — Power on once so IndigOS creates all your folders (`/GBA`, `/PS1`, `/SNES`, `/system`, `/saves`, `/backups`, etc.), then copy your legally owned ROMs and any needed BIOS files into `/system` (exact lowercase names like `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`).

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

Everything needed to compile IndigOS yourself is in this repo (runs cleanly in Podman or Docker):

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

See **[TECHNICAL.md](TECHNICAL.md)** for the full kernel, GPU, Device Tree, patch, and Buildroot reference.

</details>

---

## About, Credits & Disclaimer

IndigOS started as a personal learning project to figure out how Linux handheld OSes are built from scratch — using AI coding assistance along the way to help write the custom C apps, untangle configs, and track down hardware bugs. Every feature, button fix, and release image is tested directly on my own Anbernic RG35XX PRO.

**Need Help or Found a Bug?** Run into a snag, have a question, or want to share an idea? Open a post in [GitHub Issues](../../issues) and I'll do my best to help!

**Credits:** Huge thanks to ROCKNIX, Linux, U-Boot, ARM Trusted Firmware, Buildroot, Mesa Panfrost, stb_image & stb_truetype, and RetroArch / libretro.

**Legal Disclaimer & No Warranty:** IndigOS, its source tree, and any release images are provided "AS IS" without warranty of any kind. Flashing or running custom firmware (including custom boot splashes or extra downloaded cores) is done at your own risk — always back up your SD card and saves first. No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
