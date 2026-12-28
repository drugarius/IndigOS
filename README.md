# IndigOS v2.0 — Anbernic RG35XX PRO 🎮✨

Fast, lightweight, and built from scratch to just play games.

Welcome to IndigOS v2.0 — a minimal, AI-assisted custom Linux OS made for the Anbernic RG35XX PRO. It boots in about 5 seconds straight into a clean graphical launcher and RetroArch, without heavy frontends, bloat, or endless setup menus. Flash it, add your games, and play.

- Just here to play games? Everything you need is right below in plain English.
- Into Linux, kernels, or Buildroot? Check out [TECHNICAL.md](TECHNICAL.md) for the full under-the-hood breakdown.

---

## What's New in v2.0

IndigOS v2.0 is a full redesign of the launcher and everyday quality of life, while still keeping the download at just 129 MB:

- New graphical UI across every screen
  - Replaced the old text menus with a clean 640x480 interface on Home, Browse Games, Settings, System Info, Clock, Backups, Controls Guide, Wi-Fi Manager, Input Tester, and Power Options.
  - Added a one-time Welcome to IndigOS v2.0 card on fresh flashes with scrollable quick tips.
- 6 synced themes (Launcher + RetroArch)
  - Pick between Indigo (default), Crimson, Emerald, Amber Gold, Ocean Blue, and Monochrome in Settings.
  - Changing your theme updates the launcher immediately and automatically switches RetroArch to a matching pitch-black neon look.
- Live text size, clock format, and pop-up sliders
  - Switch between Compact, Standard, and Large text live in Settings.
  - Toggle 12-hour (AM/PM) or 24-hour time with `Y` inside Date & Time.
  - Changing volume (`Vol +/-`) or screen brightness (`Menu + Vol +/-`) brings up a theme-matched slider bar on any screen.
- Upgraded Game Browser + "Surprise Me!"
  - Color-coded console tags across all systems, plus Favorites (`Y`) and a Per-Game Core Picker (`X`) that remembers your choice.
  - Can't decide what to play? Use Surprise Me! in Browse Games (or press `SELECT` inside any console folder) to roll a random game.
- Pick-up-and-play quick resume
  - Flip through your last 5 games right from the Home screen with Left/Right.
  - Turn on Boot to Last Game and Auto Save & Load State in Settings so powering on drops you right back where you left off (hold `B` during boot anytime to skip straight to Home).
- Custom boot splashes + cleaner controls
  - Pick from 5 built-in boot splashes with a live loading bar, or add your own photo as `boot.jpg`.
  - Consolidated Reboot and Power Off into a single Power pop-up menu.
  - Fixed the swapped X and Y face buttons across the entire OS (Launcher, Button Tester, RetroArch `MENU + X`, and DraStic).

> Psst... hidden Easter eggs! 👀  
> There are 5 original secret games tucked away inside IndigOS v2.0. No screenshots or spoilers here — head into `Browse Games -> IndigOS Games` to read the riddles and start the scavenger hunt. If you ever get stuck, clicking a locked riddle lets you ask for an easier hint.

---

## Screenshots (Captured Live on an RG35XX PRO)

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

## Included Systems (18 Built-In Emulators)

- Handhelds
  - Game Boy Advance: gpSP (fast-forward ready), mGBA, VBA-M
  - Game Boy / Game Boy Color: Gambatte, SameBoy
  - Nintendo DS: melonDS, DeSmuME (plus a built-in menu slot if you drop in your own `aarch64` standalone DraStic)
  - PlayStation Portable (PSP): PPSSPP
- Home Consoles
  - NES & SNES: FCEUmm, Snes9x
  - Sega Genesis / Master System / Game Gear / Sega CD: Genesis Plus GX
  - PC Engine / TurboGrafx-16 / CD: Beetle PCE FAST (CD games require lowercase `syscard3.pce` in `/roms/system/`)
  - PlayStation 1: SwanStation, PCSX-ReARMed
  - Nintendo 64: ParaLLEl N64, Mupen64Plus-Next
  - Sega Dreamcast: Flycast
  - GameCube (Experimental): Dolphin (best for light/2D games — heavy 3D titles push past this handheld's hardware)

> Note on extra cores: All 18 built-in cores are locked so RetroArch updates won't overwrite them. You can turn Wi-Fi on and download extra 2D cores (Atari, Arcade, WonderSwan, Neo Geo Pocket, etc.) through RetroArch's Online Updater -> Core Downloader, though it's best to skip untested 3D cores since they can be unstable on this chip.

---

## Controls & Hotkeys

| Where | Buttons | What It Does |
| :--- | :--- | :--- |
| Menus | D-Pad / Left Stick | Move |
| Menus | `A` / `Start` | Open / Confirm / Preview Splash |
| Menus | `Left` / `Right` | Switch Last 5 Games, Themes, Splashes, Settings, or Pages |
| Menus | `B` | Go Back |
| Game Browser | `A` / `X` / `Y` | Play / Pick Core / Favorite |
| Game Browser | `SELECT` | Surprise Me! (Random Game) |
| Game Browser | `L1` / `R1` | Jump Page Up / Down |
| Anywhere | `Vol+` / `Vol-` | Speaker Volume (saved automatically) |
| Anywhere | `Menu + Vol+` / `Vol-` | Screen Brightness (saved automatically) |
| Anywhere | `Power` (quick tap) | Sleep / Wake |
| Anywhere | `Power` (hold ~2.5s) | Safe Power Off |
| Anywhere | `Menu + Select` (hold 1.5s) | Force-Quit a Frozen Game |
| In-Game | `Menu + X` | Open RetroArch Quick Menu |
| In-Game | `Menu + R1` / `L1` | Save State / Load State |
| In-Game | `Menu + R2` | Toggle Fast-Forward |
| In-Game | `Menu + Start` (x2) | Quit Back to IndigOS |

---

## Quick Start Setup

1. Download & Flash
   - Grab `indigos-rg35xx-pro-v2.0.img.gz` from [Releases](../../releases) and flash it to a microSD card (TF1 slot) using BalenaEtcher, Raspberry Pi Imager, or Rufus.
2. Expand the ROMS Partition
   - To keep the download tiny (129 MB), partition 3 (`ROMS`, FAT32) starts at 64 MB. Expand it to fill your card using GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility.
   - Using two SD cards? Any FAT32 card in TF2 is picked up automatically.
3. Boot Once & Add Your Games
   - Turn on your RG35XX PRO once so IndigOS creates all your folders (`/GBA`, `/PS1`, `/SNES`, `/system`, `/saves`, `/backups`, etc.).
   - Copy your legally owned ROMs into their matching console folders, and put any needed BIOS files into `/system` (exact lowercase names like `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`).
4. Built-In Extras (Optional)
   - Custom Boot Splash:
     - Rename any photo (`640x480` looks sharpest, keep under ~2 MB) to lowercase `boot.jpg` or `boot.png` and drop it in `/roms/config/`.
     - Pick Custom under Settings -> Boot Splash and press `A` to preview.
     - Keep the bottom ~80 px simple so the boot progress bar stays easy to read. Missing or broken images fall back safely to stock.
   - Wi-Fi & Wireless Transfers (SSH / SFTP):
     - Put your Wi-Fi Name on line 1 and Password on line 2 of `wifi.txt` on your `ROMS` partition, then turn Wi-Fi & SSH/SFTP ON from Home.
     - Connect to `root@<IP>` (password: `rg35xx`) to drop games directly into `/roms/`. Wi-Fi stays completely off whenever you aren't using it.
   - One-Click Backups:
     - Back up your saves, save states, favorites, and configs into `/roms/backups/` anytime from Settings before upgrading or swapping SD cards.
   - Custom Clock (Time-Travel Friendly):
     - Set any date/time in Settings -> Date & Time (press `Y` for 12h/24h). Turning Wi-Fi on will never overwrite your custom clock unless you press `X` to sync internet time.
   - Standalone DraStic (NDS):
     - Copy your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Left Stick moves the stylus, `L3` taps, `L2` swaps screens, `R2` fast-forwards.
5. Charging Tip
   - Use a standard 5V/2A charger and avoid high-wattage USB-C PD fast chargers. If a drained battery ever acts strange on a PD brick, unplug it, tap Reset, and charge with a regular 5V/2A block.

---

## Building From Source

Everything needed to build IndigOS yourself is included in this repo (runs cleanly in Podman or Docker):

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

See [TECHNICAL.md](TECHNICAL.md) for kernel patches, GPU notes, Device Tree details, and Buildroot internals.

---

## About This Project

IndigOS started as a personal learning project to figure out how Linux handheld OSes are built from scratch — using AI coding assistance along the way to write the custom C apps, untangle configs, and track down hardware bugs. Every feature, button fix, and release image is tested directly on my own Anbernic RG35XX PRO. Hope you have as much fun playing on it as I had putting it together.

### Credits

Big thanks to the open-source projects that make custom handheld firmware possible: ROCKNIX, Linux, U-Boot, ARM Trusted Firmware, Buildroot, Mesa Panfrost, stb_image & stb_truetype, and RetroArch / libretro.

### Legal Disclaimer & No Warranty

IndigOS, its source tree, and any release images are provided "AS IS" without warranty of any kind. Flashing or running custom firmware (including custom boot splashes or extra downloaded cores) is done at your own risk — always back up your SD card and saves first.

No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
