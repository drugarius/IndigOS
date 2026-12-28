# IndigOS (v1.2) — Anbernic RG35XX Pro *(AI-Assisted Project)*

**Fast, clean, and built from scratch for retro gaming.**

**IndigOS** is a lightweight (~5-second boot!) custom Linux OS made for the **Anbernic RG35XX Pro** (Allwinner H700, 1 GB LPDDR3 RAM). It starts with a custom boot splash and live loading bar, then drops you straight into a snappy menu with a built-in Game Browser, Favorites, Per-Game Core Picker, Quick Resume, and clean RetroArch — with **18 pre-tuned emulators**, zero bloat, and zero background Wi-Fi battery drain.

> **New to flashing custom OSes?** Everything you need is right below in plain English.  
> **Linux tinkerer or developer?** Check out **[TECHNICAL.md](TECHNICAL.md)** for the full kernel, Buildroot, GPU, and patch breakdown!

---

## Screenshots *(Captured Live from RG35XX Pro 640×480 Hardware)*

| Boot Splash & Live Loading Bar (`Retro Pixel`) | Main Launcher (`Indigo` + Live RAM) |
| :---: | :---: |
| ![IndigOS Boot Splash](screenshots/07-boot-splash.png) | ![IndigOS Main Launcher](screenshots/01-indigos-launcher.png) |

| Built-In Game Browser & Favorites | Settings, CPU Profiles & Tools (v1.2) |
| :---: | :---: |
| ![IndigOS Game Browser](screenshots/09-browse-games.png) | ![IndigOS Settings v1.2](screenshots/08-settings-v12.png) |

| Custom Date & Time (RTC + Optional Wi-Fi Sync) | Scrollable Installed Cores (`Ocean Blue`) |
| :---: | :---: |
| ![IndigOS Custom RTC](screenshots/10-custom-rtc.png) | ![IndigOS Installed Cores](screenshots/06-installed-cores.png) |

---

## What's New in v1.2

- **5 Built-In Boot Splashes + Your Own Photo + Live Loading Bar:** Watch your handheld boot cleanly from `15%` to `100%` with a color-matched progress bar. Pick from **5 built-in splashes** (**Retro Pixel** default, **Minimal Glow**, **Dystopian Neon**, **Retro Console**, **Cosmic Prism**), preview them fullscreen in Settings, or drop your own photo as **`/roms/config/boot.jpg`** (or `boot.png`)!
- **Built-In Game Browser, Favorites & Per-Game Core Picker:** Jump straight into your games without hunting through folders! Press **`A`** to play, **`X`** to pick which emulator core a specific game uses (saved automatically), **`Y`** to favorite (`*`), and **`L1 / R1`** to skip pages fast.
- **Quick-Resume Switcher (Last 5 Games):** Press **Left / Right** right on the main menu's **Resume** row to flip through your last 5 played games and dive right back in.
- **CPU Power Profiles:** Switch live in Settings between **Battery Saver** (1.00 GHz max for extra-long 2D battery life), **Balanced** (default auto-scaling), and **Performance** (unlocks full 1.51 GHz Turbo for tougher 3D games & fast-forward).
- **One-Click Save & Config Backups:** Back up all your saves, save states, favorites, and settings into a single compressed file in `/roms/backups/` anytime — peace of mind before upgrading or swapping SD cards!
- **Customizable Clock (RTC) + Optional Wi-Fi Sync:** Set any date/time right on the device (great for accurate saves *or* Pokémon/Animal Crossing time-travel!). Turning Wi-Fi on will **never** overwrite your custom date — press **`X`** anytime you want to snap back to real internet time.
- **Built-In Controls & Custom Splash Guide:** Forget a button combo? Open the 2-page cheat sheet right inside **Settings, Themes & System**.
- **Cleaner UI & Reliability Polish:** Crisp, easier-to-read RetroArch notifications and top-right Live RAM badge, a cold-boot fix so controls always respond right away in RetroArch, and still just **`129 MB`** to download!

---

## What's Under the Hood *(Core Stack)*

- **Bootloader & Kernel:** Mainline U-Boot 2026.01 + Mainline Linux 7.3.5 tuned for the Allwinner H700 (4× Cortex-A53 up to 1.51 GHz, open-source Mesa Panfrost graphics, smooth screen dimming, live battery %, sleep/wake, on-demand Wi-Fi, 512 MB compressed zram memory boost, and automatic SD card error checking).
- **Minimal Linux System:** Buildroot 2026.02.3 LTS — lean, fast, and clean, leaving over 100 MB free on the OS partition.
- **Custom IndigOS Apps:** Lightweight C launcher (`rg35xx-launcher`), graphical boot splash renderer (`rg35xx-splash`), and unified button/analog-stick/volume/brightness/sleep daemon (`rg35xx-pad`).
- **Emulation Frontend:** RetroArch v1.22.2 (Ozone UI) with custom handheld fixes for smooth fast-forward, reliable controls, crisp 640×480 popups, and an optional HTTPS Online Core Downloader.

*(For the full technical breakdown — kernel patches, GPU/GBM fixes, OPP speed steps, and Buildroot details — see **[TECHNICAL.md](TECHNICAL.md)**.)*

---

## Included Systems & Emulators *(18 Built-In + Optional DraStic)*

- **NES / Famicom:** FCEUmm
- **SNES / Super Famicom:** Snes9x
- **Sega Genesis / Master System / Game Gear / Sega CD:** Genesis Plus GX
- **PC Engine / TurboGrafx-16 / CD:** Beetle PCE FAST *(Cartridge games work out of the box; CD games need lowercase `syscard3.pce` in `/roms/system/`)*
- **Game Boy / Game Boy Color:** Gambatte, SameBoy
- **Game Boy Advance:** gpSP *(fast-forward ready)*, mGBA, VBA-M
- **PlayStation 1:** SwanStation *(sharp 3D)*, PCSX-ReARMed *(fast & light)*
- **Nintendo 64:** ParaLLEl N64, Mupen64Plus-Next
- **Nintendo DS:** melonDS, DeSmuME *(+ built-in menu slot if you supply your own `aarch64` standalone DraStic)*
- **Sega Dreamcast:** Flycast
- **PlayStation Portable (PSP):** PPSSPP *(with cutscene support & tuned presets)*
- **GameCube *(Experimental)*:** Dolphin *(best for light/2D titles — heavy 3D games push past the H700's hardware limits)*

> **Tip on the Online Core Downloader:** All 18 built-in cores are locked so RetroArch's updater won't overwrite our custom-tuned builds. Feel free to download extra 2D/classic cores (Atari, Arcade, WonderSwan, Neo Geo Pocket, etc.), but avoid untested 3D cores from the downloader as they can be unstable on this chip.

---

## Controls & Hotkeys

| Where | Buttons | What It Does |
| :--- | :--- | :--- |
| **Launcher** | D-Pad / Left Stick | Move |
| **Launcher** | `A` / `Start` | Open / Confirm / Preview Boot Splash |
| **Launcher** | `Left` / `Right` | Switch Last 5 Games, Themes, Splashes, CPU Profile, or Pages |
| **Launcher** | `B` | Go Back |
| **Game Browser** | `A` / `X` / `Y` | Launch Game / Pick Core / Toggle Favorite (`*`) |
| **Game Browser** | `L1` / `R1` | Jump Page Up / Down |
| **Anywhere** | `Vol+` / `Vol-` | Speaker Volume *(saved automatically)* |
| **Anywhere** | `Menu + Vol+` / `Vol-` | Screen Brightness *(saved automatically)* |
| **Anywhere** | `Power` *(quick tap)* | Sleep / Wake |
| **Anywhere** | `Power` *(hold ~2.5s)* | Safe Power Off |
| **Anywhere** | `Menu + Select` *(hold 1.5s)* | Force-Quit a Frozen Game |
| **In-Game (RetroArch)** | `Menu + X` | Open RetroArch Quick Menu |
| **In-Game (RetroArch)** | `Menu + R1` / `L1` | Save State / Load State |
| **In-Game (RetroArch)** | `Menu + R2` | Toggle Fast-Forward |
| **In-Game (RetroArch)** | `Menu + Start` *(x2)* | Quit Game Back to IndigOS |

---

## First-Time Setup *(Quick Start)*

1. **Download & Flash:** Grab `indigos-rg35xx-pro-v1.2.img.gz` from **[Releases](../../releases)** and flash it to a microSD card (TF1 slot) using BalenaEtcher, Raspberry Pi Imager, Rufus, or `dd`.
2. **Expand the `ROMS` Partition *(Important!)*:** To keep downloads tiny (`129 MB`), the `ROMS` partition starts at 64 MB. Before copying games, expand partition 3 (`ROMS`, FAT32) to fill your card using GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility. *(Using two SD cards? A FAT32 card in TF2 is picked up automatically!)*
3. **Boot Once:** Turn on your RG35XX Pro — IndigOS automatically creates all your game, save, and config folders on `ROMS`.
4. **Add Your Own Games & BIOS:** Copy your legally owned ROMs into folders like `/GBA`, `/PS1`, `/SNES`, etc., and any needed BIOS files into `/system` *(names are case-sensitive — e.g., `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`)*.
5. **Optional Extras (All Easy & Built-In!):**
   - **Custom Boot Splash:** Rename any photo (`640×480` 4:3 recommended, under ~2 MB) to lowercase `boot.jpg` or `boot.png`, drop it in `/roms/config/`, pick **Custom** in **Settings → Boot Splash**, and press **`A`** to preview! *(Keep the bottom ~80 px simple so the loading bar stays easy to read. Missing or broken images safely fall back to stock.)*
   - **Wi-Fi & Wireless Transfers (SSH/SFTP):** Open `wifi.txt` on your `ROMS` partition, add one or more Wi-Fi Name + Password pairs, and toggle **Wi-Fi & SSH/SFTP** ON in the launcher. Connect to `root@<IP>` (password: `rg35xx`) — Wi-Fi stays completely OFF when you don't need it!
   - **Download More Cores:** Turn Wi-Fi ON → open **RetroArch → Online Updater → Update Core Info Files** → browse **Core Downloader**.
   - **Standalone DraStic (NDS):** Drop your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Controls: Left Stick = stylus, `L3` = tap, `L2` = swap screens, `R2` = fast-forward.
6. **Charging Tip:** Use a standard **5V/2A** charger (avoid high-wattage USB-C PD fast chargers). If a PD charger or drained battery ever acts quirky, unplug it, tap **Reset**, and charge with a 5V/2A block.

---

## Building From Source

IndigOS builds cleanly inside a Podman (or Docker) container using Buildroot `2026.02.3`:

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

Your ready-to-flash image appears at `output/images/sdcard.img`. See **[TECHNICAL.md](TECHNICAL.md)** for full architecture notes, custom packages, and patch details.

---

## About This Project *(AI-Assisted Learning Project)*

IndigOS started as a fun, hands-on way to learn how a real Linux OS is built from scratch — using AI coding assistance to help wire up Buildroot packages, write the custom C tools (`rg35xx-launcher`, `rg35xx-pad`, `rg35xx-splash`), tune device settings, and track down tricky bugs. Every single feature, fix, and release image is tested directly on real Anbernic RG35XX Pro hardware. Happy gaming! 🎮

## Credits

Standing on the shoulders of an amazing open-source handheld community — huge thanks to **ROCKNIX**, **Mainline Linux**, **U-Boot**, **ARM Trusted Firmware**, **Buildroot**, **Mesa Panfrost**, **stb_image**, and **RetroArch / libretro**!

## Legal Disclaimer & No Warranty

This software, build tree, and any release images are provided **"AS IS"**, without warranty of any kind, express or implied. By downloading, building, flashing, or running IndigOS (including optional custom boot splash images or extra downloaded cores), you accept full responsibility for any risk, including bricked hardware, charging/battery issues, SD card corruption, or data/save loss. Always back up your SD card and saves first.

No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; users are solely responsible for supplying legally owned software. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
