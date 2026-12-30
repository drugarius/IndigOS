<div align="center">

# IndigOS v2.2 — Anbernic RG35XX PRO 🎮✨

**~3-second boots, dual microSD support, on-device Wi-Fi, and built from scratch to just play games — in Lite & PortMaster Editions.**

[![Device](https://img.shields.io/badge/Device-RG35XX%20PRO-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Version](https://img.shields.io/badge/Release-v2.2-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Lite](https://img.shields.io/badge/Lite-103%20MB-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![PortMaster](https://img.shields.io/badge/PortMaster-121%20MB-8B5CF6?style=for-the-badge&labelColor=4B0082)](../../releases)
[![Boot](https://img.shields.io/badge/Boot%20Time-~3%20sec-8B5CF6?style=for-the-badge&labelColor=4B0082)](#)
[![Cores](https://img.shields.io/badge/Built--In%20Cores-18-8B5CF6?style=for-the-badge&labelColor=4B0082)](#included-systems)

[Choose Your Edition](#choose-your-edition) · [What's New](#whats-new-in-v22) · [Screenshots](#screenshots) · [Systems](#included-systems) · [Controls](#controls--hotkeys) · [Quick Start](#quick-start-setup) · [Technical Docs](TECHNICAL.md)

</div>

---

Welcome to **IndigOS v2.2** — a minimal, AI-assisted custom Linux OS made for the Anbernic RG35XX PRO. It boots in ~3 seconds straight into a clean graphical launcher and RetroArch, with no heavy frontends, no bloat, and no endless setup menus. Flash it, add your games, and play.

---

## Choose Your Edition

Both editions share the exact same ~3-second boot, dual-SD (`TF1 + TF2`) support, on-device Wi-Fi scanner & keyboard, low-battery alerts, 6 synced themes, 18 locked RetroArch cores, and hardware RAM health tester — just pick whether you also want native PC ports via PortMaster:

| Edition | Download | Best For |
| :--- | :---: | :--- |
| **IndigOS v2.2 Lite** (`indigos-rg35xx-pro-v2.2-lite.img.gz`) | **103 MB** | Pure retro emulation — smallest, cleanest, zero extra runtimes |
| **IndigOS v2.2 PortMaster** (`indigos-rg35xx-pro-v2.2-portmaster.img.gz`) | **121 MB** | Everything in Lite **+** full native `aarch64` PortMaster support (Stardew Valley, Morrowind/OpenMW, indie PC ports), crackle-free OpenAL audio, and 1-click official PortMaster installer |

---

## What's New in v2.2

- **~3-Second Fast Boot (Clean-Shutdown Smart Mount)**
  - Clean Power Off / Reboot now leaves a lightweight clean-shutdown marker so the next boot skips slow full-disk `fsck.fat` scans (saving 10–30+ seconds on large 64 GB / 128 GB microSD cards!) while zram swap, audio unmute, and logs initialize in the background.
  - Hard resets, dead batteries, or dirty cards pulled from a PC still auto-repair safely with `fsck.fat -a`.
- **Full Dual-SD Card (`TF1 + TF2`) Support & Graphical SD Card Transfer**
  - Plug any FAT32 or exFAT card into **TF2** and IndigOS mounts it automatically at `/roms2` without touching TF1 — keep ROMs on TF1, expand onto TF2, or mix both!
  - **Browse Games**, **DraStic**, **Surprise Me!**, and **Favorites** merge both cards alphabetically with green `SD2` badges (plus 1-level ROM subfolder scanning for ROM hacks and multi-file sets), **System Info** displays side-by-side TF1 & TF2 storage bars, and **Save Backups** auto-mirror onto `/roms2/backups/`.
  - New graphical **`SD Card Transfer (TF1 <-> TF2)`** tool (`Settings -> Game Options`) moves or copies individual games, subfolders (`DIR` badges), whole folders, or saves/states with live progress bars, exact byte-size verification, and **automatic RetroArch playlist, History, and Favorites relinking**!
- **On-Device Wi-Fi Scanner, On-Screen Keyboard & Live Connection Steps**
  - Scan nearby Wi-Fi networks, pick one, and enter your password right on the handheld with a theme-matched 3-page on-screen keyboard (`DEL`, shift, symbols, open networks, manual hidden-SSID entry) — **radio stays 100% OFF until you want it** (even scanning powers the radio right back off!).
  - Faster connection polling (`0.2s` link checks + faster DHCP) with live `[1/4]` → `[4/4]` step progress streamed right onto the screen.
- **4-Layer Low Battery Notifications & Safe Auto-Save Shutdown**
  - **In-game RetroArch toasts** at **≤15%**, **≤10%**, and repeating **≤5%** (`CRITICAL BATTERY - Plug in NOW!`).
  - **Hardware LED blink** across *every* engine (RetroArch, DraStic, PortMaster, Launcher): slow red/green warning blink at ≤15%, fast urgent blink at ≤5%, snaps back to solid green the second you plug in a charger.
  - **Launcher red `LOW XX%` pill** in the top bar whenever ≤15% and unplugged.
  - **Safe Auto-Save Shutdown at ≤3%:** Tells RetroArch to save SRAM + auto-savestate, flushes `sync`, and powers off cleanly before the battery can hard-cut and corrupt saves or SD cards.
- **Built-In Hardware RAM Health Test (`Settings -> System -> Hardware RAM Test`)**
  - A 1-click ~4-second physical LPDDR3 bit-flip scanner (up to 512 MB via `/proc/self/pagemap`). Confirms **`RAM HEALTHY!`** or pinpoints the exact defective physical address range and saves `/roms/ram-health-report.txt` so you can request a custom Device Tree patch!
- **Cleaner Home Screen & Organized Settings Folders**
  - **`Browse Games`** is now right at the top of the Home Screen (1 tap of `A` from boot!).
  - **Settings** is neatly organized into **`System`**, **`Customization`**, **`Game Options`**, and **`Wi-Fi & SSH/SFTP`**.
- **Crackle-Free PortMaster Audio *(PortMaster Edition)***
  - Baked tuned `/etc/openal/alsoft.conf` (`period_size = 2048`, `periods = 4`, `mmap = false`) into PortMaster Edition to eliminate ALSA buffer-underrun crackling in OpenMW/Morrowind, Stardew Valley, and other OpenAL ports.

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

- **Full 640x480 graphical UI** across Home, Browse Games, Settings (`System` / `Customization` / `Game Options` / `Wi-Fi`), SD Card Transfer, Hardware RAM Test, System Info, Clock, Backups, Controls Guide, Input Tester, and Power Options.
- **6 synced themes** (Indigo, Crimson, Emerald, Amber Gold, Ocean Blue, Monochrome) that update both the launcher and RetroArch's pitch-black neon theme together.
- **Live text size** (`Compact` / `Standard` / `Large`), **12h/24h clock** (`Y` in Date & Time), and theme-matched Volume & Brightness pop-up sliders on any screen.
- **Color-coded Game Browser** merging TF1 + TF2 (`SD2` badges) with 1-level subfolder support, Favorites (`Y`), Per-Game Core Picker (`X`), **Surprise Me!** random picker (`SELECT`), and last-5 Quick-Resume on Home.
- **Pick-up-and-play options:** Optional **Boot to Last Game** and **Auto Save & Load State** in `Settings -> Game Options` (hold `B` during boot to skip to Home anytime).
- **5 built-in boot splashes** with a live loading bar, plus custom `boot.jpg` / `boot.png` support and corrected dual analog sticks + `X`/`Y` hardware button mapping.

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
| **SD Card Transfer** | `A` · `Y` · `SELECT` · `X` | Move · Copy · Move Whole Folder · Flip TF1 ↔ TF2 |
| **Anywhere** | `Vol +/-` · `Menu + Vol +/-` | Volume · Screen Brightness (saved automatically) |
| **Anywhere** | `Power` tap · `Power` hold 2.5s | Sleep / Wake · Safe Power Off |
| **Anywhere** | `Menu + Select` (hold 1.5s) | Force-Quit a Frozen Game |
| **In-Game** | `Menu + X` · `Menu + Start` (x2) | RetroArch Quick Menu · Quit to IndigOS |
| **In-Game** | `Menu + R1` · `Menu + L1` · `Menu + R2` | Save State · Load State · Fast-Forward |

---

## Quick Start Setup

1. **Download & Flash** — Grab either `indigos-rg35xx-pro-v2.2-lite.img.gz` (**103 MB**) or `indigos-rg35xx-pro-v2.2-portmaster.img.gz` (**121 MB**) from [Releases](../../releases) and flash it to a microSD card (TF1) with BalenaEtcher, Raspberry Pi Imager, or Rufus.
2. **Expand `ROMS` (or Add a 2nd Card in TF2)** — To keep the download small, TF1's partition 3 (`ROMS`, FAT32) starts at 64 MB. Expand it with GParted/Disks (Linux), DiskGenius/MiniTool (Windows), or Disk Utility (Mac) — or simply pop any FAT32 / exFAT card into **TF2** and IndigOS mounts it automatically at `/roms2`!
3. **Boot Once & Add Games** — Power on once so IndigOS creates all your folders (`/GBA`, `/PS1`, `/SNES`, `/system`, `/saves`, `/backups`, etc.), then copy your legally owned ROMs (onto TF1 `/roms/`, TF2 `/roms2/`, or both!) and any needed BIOS files into `/roms/system` (exact lowercase names like `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`).
4. **Optional — Setting up PortMaster *(PortMaster Edition)*** — Connect to Wi-Fi right from `Settings -> Wi-Fi & SSH/SFTP`, open `Browse Games -> PortMaster & Ports`, and select **`Install_PortMaster`**! It downloads the official PortMaster release and wires up all IndigOS controller/Panfrost hooks automatically.

> [!TIP]
> **Charging Tip:** Use a standard **5V/2A** charger and avoid high-wattage USB-C PD fast chargers. If a drained battery ever acts quirky on a PD brick, unplug it, tap Reset, and charge with a 5V/2A block.

<details>
<summary><b>Built-In Extras (Custom Boot Splash, On-Device Wi-Fi / SSH, Dual-SD Transfer, Backups, Custom Clock, DraStic)</b></summary>

- **Custom Boot Splash**
  - Rename any photo (`640x480` looks sharpest, keep under ~2 MB) to lowercase `boot.jpg` or `boot.png` and place it in `/roms/config/`.
  - Pick Custom in `Settings -> Customization -> Boot Splash` and press `A` to preview. Keep the bottom ~80 px simple so the loading bar stays easy to read (missing or invalid files safely fall back to stock).
- **On-Device Wi-Fi & Wireless Transfers (SSH / SFTP)**
  - Open `Settings -> Wi-Fi & SSH/SFTP` to scan nearby networks and type your password with the built-in on-screen keyboard (or add SSID/Password pairs to `/roms/wifi.txt`).
  - Connect to `root@<IP>` (password: `rg35xx`) to drop games straight into `/roms/` or `/roms2/`. Wi-Fi stays 100% off whenever you aren't using it.
- **Dual-SD Transfer & One-Click Backups**
  - Open `Settings -> Game Options -> SD Card Transfer` to move/copy ROMs, subfolders, or saves between TF1 and TF2 with automatic RetroArch playlist relinking.
  - Back up your saves, save states, favorites, and configs into `/roms/backups/` (automatically mirrored to `/roms2/backups/` when TF2 is inserted!) anytime from `Settings -> Game Options -> Backup Saves & Configs`.
- **Custom Clock (Time-Travel Friendly)**
  - Set any date/time in `Settings -> System -> Date & Time` (press `Y` for 12h/24h). Turning Wi-Fi on never overwrites your clock unless you press `X` to sync internet time.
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
> Budget handheld hardware can have surprising unit-to-unit quirks — on my own personal RG35XX PRO, random crashes and file corruption turned out to be a physically defective 8 MB block inside the RAM chip, which we mapped and permanently fenced off in the Linux Device Tree! You can run **`Settings -> System -> Hardware RAM Test`** right on your handheld in ~4 seconds — if it ever flags bad pages, attach `/roms/ram-health-report.txt` in an issue and I'm happy to help put together a custom DTB patch for you!

---

## About, Credits & Disclaimer

IndigOS started as a personal learning project to figure out how Linux handheld OSes are built from scratch — using AI coding assistance along the way to help write the custom C apps, untangle configs, and track down hardware bugs. Every feature, button fix, and release image is tested directly on my own Anbernic RG35XX PRO.

**Credits:** Huge thanks to ROCKNIX, PortMaster, Linux, U-Boot, ARM Trusted Firmware, Buildroot, Mesa Panfrost, stb_image & stb_truetype, and RetroArch / libretro.

**License:** IndigOS's original custom utilities (`rg35xx-launcher`, `rg35xx-pad`, `rg35xx-splash`), scripts, artwork, and build configurations are licensed under **[CC BY-NC-SA 4.0 (Non-Commercial)](LICENSE)** (`Copyright (c) 2026 drugarius`) — free for personal and community use with credit, **no commercial selling or paid SD-card bundling** without written permission. Interested in a commercial or hardware distribution license? Feel free to reach out via [GitHub Issues](../../issues) (`@drugarius`)! Upstream Linux, U-Boot, Mesa, and RetroArch components remain under their own original open-source licenses.

**Legal Disclaimer & No Warranty:** IndigOS, its source tree, and any release images are provided "AS IS" without warranty of any kind. Flashing or running custom firmware (including custom boot splashes, PortMaster ports, or extra downloaded cores) is done at your own risk — always back up your SD card and saves first. No game ROMs, console BIOS/firmware files, commercial PC game files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
