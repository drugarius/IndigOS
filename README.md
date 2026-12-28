# 🎮 IndigOS v2.0 — Anbernic RG35XX PRO

### Fast, clean, and built from scratch to just *play games*. ✨

Welcome to **IndigOS v2.0**! This is a lightweight, AI-assisted custom OS built from scratch for the **Anbernic RG35XX PRO** that boots in ~5 seconds straight into a sleek, crisp launcher and RetroArch — no heavy menus, no clutter, and no endless setup screens.

Just flash it, drop in your games, and press play. 🕹️

> 👋 **Just here to play games?** Everything you need is right below in plain English.  
> 🛠️ **Curious about the Linux / kernel / Buildroot side?** Check out **[TECHNICAL.md](TECHNICAL.md)** for the full under-the-hood nerd stuff!

---

## 🎉 What's Big in v2.0

IndigOS v2.0 is a **ground-up visual and quality-of-life overhaul**:

- 🎨 **Brand-New Graphical UI Everywhere:** Every single screen — Home, Game Browser, Settings, System Info, Clock, Backups, Controls Guide, and Power pop-up — now runs in a crisp, modern graphical layout with smooth fonts and glowing accents.
- 🌈 **6 Themes That Sync Launcher *and* RetroArch:** Pick from **Indigo** (default), **Crimson**, **Emerald**, **Amber Gold**, **Ocean Blue**, or **Monochrome** in Settings. Your color choice automatically themes **both** IndigOS and a matching pitch-black neon look inside RetroArch!
- 🔤 **Live Text Size & Clock Format:** Switch between **Compact**, **Standard**, and **Large** text on the fly, and toggle **12-hour (AM/PM)** or **24-hour** time right from Date & Time.
- 🔊 **Live Volume & Brightness Pop-Ups:** Adjusting volume or screen brightness now pops up a sleek theme-matched slider bar on any screen.
- 🏷️ **Color-Coded Game Browser + 🎲 "Surprise Me!":** Systems now have clean color-coded console tags, Favorites (`Y`), and a Per-Game Core Picker (`X`). Can't decide what to play? Hit **Surprise Me!** (or press `SELECT` inside any console folder) and let IndigOS roll a random game for you!
- ⚡ **Pick-Up-and-Play Quick Resume:** Flip through your **last 5 games** right from Home, or turn on **Boot to Last Game** + **Auto Save & Load State** in Settings so powering on drops you straight back into your game *(hold `B` on boot to skip to Home anytime)*.
- 🖼️ **5 Built-In Boot Splashes + Your Own Photo:** Choose from 5 built-in startup screens with a live loading bar, or drop your own photo in as `boot.jpg`!
- 🔧 **Hardware X/Y Button Fix & Clean Power Menu:** Fixed the swapped X and Y buttons across the whole OS, moved Reboot & Power Off into a neat pop-up bubble, and added a handy first-boot Welcome card.

> 🕵️ **Psst... Hidden Easter Eggs!**  
> There are **5 original secret games** hidden inside IndigOS v2.0! We're not spoiling them with screenshots — if you're up for a mini scavenger hunt, head to **`Browse Games → IndigOS Games`** to read the riddles and start tracking them down. *(No pressure if you're stuck — tapping a locked riddle can give you an easier clue!)* 👀

---

## 📸 Screenshots *(Captured Live on an RG35XX Pro)*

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

## 🕹️ Ready-to-Play Systems *(18 Emulators Built In)*

IndigOS ships pre-tuned for your RG35XX Pro out of the box:

- **Game Boy Advance:** gpSP *(fast-forward ready)*, mGBA, VBA-M
- **Game Boy / Game Boy Color:** Gambatte, SameBoy
- **PlayStation 1:** SwanStation, PCSX-ReARMed
- **Nintendo 64:** ParaLLEl N64, Mupen64Plus-Next
- **Nintendo DS:** melonDS, DeSmuME *(plus a built-in menu slot if you add your own `aarch64` DraStic)*
- **NES & SNES:** FCEUmm, Snes9x
- **Sega Genesis / Master System / Game Gear / Sega CD:** Genesis Plus GX
- **PC Engine / TurboGrafx-16 / CD:** Beetle PCE FAST *(CD games need lowercase `syscard3.pce` in `/roms/system/`)*
- **Dreamcast & PSP:** Flycast, PPSSPP
- **GameCube *(Experimental)*:** Dolphin *(best for lighter/2D games — heavy 3D titles push past this handheld's hardware)*

> 💡 **Want even more classic systems?** Turn Wi-Fi on and grab extra 2D cores (Atari, Arcade, WonderSwan, Neo Geo Pocket, etc.) inside RetroArch's **Online Updater → Core Downloader**. Our 18 built-in cores are locked so updates won't mess up your presets — just skip downloading untested 3D cores, since they can crash on this chip.

---

## 🎮 Controls & Hotkeys

| Where | Buttons | What It Does |
| :--- | :--- | :--- |
| **Menus** | D-Pad / Left Stick | Move |
| **Menus** | `A` / `Start` | Open / Confirm / Preview Splash |
| **Menus** | `Left` / `Right` | Flip Last 5 Games, Themes, Splashes, Settings, or Pages |
| **Menus** | `B` | Go Back |
| **Game Browser** | `A` / `X` / `Y` | Play / Pick Core / Favorite (`★`) |
| **Game Browser** | `SELECT` | 🎲 Surprise Me! (Random Game) |
| **Game Browser** | `L1` / `R1` | Jump Page Up / Down |
| **Anywhere** | `Vol+` / `Vol-` | Speaker Volume *(saved automatically)* |
| **Anywhere** | `Menu + Vol+` / `Vol-` | Screen Brightness *(saved automatically)* |
| **Anywhere** | `Power` *(quick tap)* | Sleep / Wake |
| **Anywhere** | `Power` *(hold ~2.5s)* | Safe Power Off |
| **Anywhere** | `Menu + Select` *(hold 1.5s)* | Force-Quit a Frozen Game |
| **In-Game** | `Menu + X` | Open RetroArch Quick Menu |
| **In-Game** | `Menu + R1` / `L1` | Save State / Load State |
| **In-Game** | `Menu + R2` | Fast-Forward |
| **In-Game** | `Menu + Start` *(x2)* | Quit Back to IndigOS |

---

## 🚀 Quick Start Setup

1. **Download & Flash:** Grab `indigos-rg35xx-pro-v2.0.img.gz` from **[Releases](../../releases)** and flash it to a microSD card (TF1 slot) with BalenaEtcher, Raspberry Pi Imager, or Rufus.
2. **Expand the `ROMS` Partition:** To keep the download tiny, the `ROMS` partition starts at 64 MB. Expand partition 3 (`ROMS`, FAT32) to fill your card with GParted (Linux), DiskGenius / MiniTool (Windows), or Disk Utility. *(Using a second SD card in TF2? Just format it FAT32 — IndigOS uses it automatically!)*
3. **Boot Once:** Power on your RG35XX Pro and IndigOS will automatically create all your folders on `ROMS` (`/GBA`, `/PS1`, `/SNES`, `/system`, `/saves`, `/backups`, etc.).
4. **Copy Your Games & BIOS:** Drop your legally owned ROMs into their console folders and any needed BIOS files into `/system` *(exact lowercase names like `syscard3.pce`, `scph5501.bin`, `gba_bios.bin`)*.
5. **Fun Extras (All Built In!):**
   - 🖼️ **Custom Boot Splash:** Rename any photo (`640×480` looks sharpest, keep under ~2 MB) to lowercase `boot.jpg` or `boot.png`, place it in `/roms/config/`, pick **Custom** in **Settings → Boot Splash**, and press `A` to preview! *(Keep the bottom ~80 px clean so the loading bar stays easy to read. Missing or broken files safely fall back to the stock splash.)*
   - 📡 **Wireless Game Transfers (Wi-Fi / SSH / SFTP):** Add your Wi-Fi Name on line 1 and Password on line 2 of `wifi.txt` on your `ROMS` partition, then toggle **Wi-Fi & SSH/SFTP** ON from Home. Connect to `root@<IP>` (password: `rg35xx`) — Wi-Fi stays completely off whenever you aren't using it.
   - 💾 **One-Click Backups:** Back up all your saves, states, favorites, and configs into `/roms/backups/` anytime from Settings before upgrading or swapping cards.
   - ⏰ **Custom Clock (Time-Travel Friendly!):** Set any date/time in **Settings → Date & Time** (and toggle 12h/24h with `Y`). Turning Wi-Fi on will **never** overwrite your clock unless you press `X` to sync internet time.
   - 🕹️ **Optional Standalone DraStic (NDS):** Copy your own `aarch64` DraStic files into `/roms/drastic/` (so `/roms/drastic/drastic` exists). Left Stick moves the stylus, `L3` taps, `L2` swaps screens, `R2` fast-forwards.
6. **🔋 Charging Tip:** Use a regular **5V/2A** charger (avoid high-wattage USB-C PD fast chargers). If a drained battery ever acts quirky on a PD brick, unplug it, tap **Reset**, and plug into a standard 5V/2A charger.

---

## 🛠️ Want to Build It Yourself?

Everything needed to compile IndigOS from source is right in this repo (runs cleanly inside Podman or Docker):

```bash
git clone --depth 1 --branch 2026.02.3 https://gitlab.com/buildroot.org/buildroot.git
podman build -t rg35xx-builder -f Containerfile .
./build.sh rg35xx_pro_defconfig
./build.sh
```

See **[TECHNICAL.md](TECHNICAL.md)** for the complete kernel, GPU, patch, and Buildroot breakdown.

---

## 💜 About This Project

IndigOS started as a personal learning project to figure out how Linux handheld OSes are built from scratch — using AI coding assistance along the way to help write the custom C apps, wire up configs, and hunt down weird hardware bugs. Every single feature, button fix, and release image is tested by hand on my own Anbernic RG35XX Pro. Hope you enjoy playing on it as much as I enjoyed building it! 🎮✨

### Credits

Huge thanks to the open-source projects that make homebrew handhelds possible: **ROCKNIX**, **Linux**, **U-Boot**, **ARM Trusted Firmware**, **Buildroot**, **Mesa Panfrost**, **stb_image & stb_truetype**, and **RetroArch / libretro**.

### Legal Disclaimer & No Warranty

IndigOS, its source tree, and any release images are provided **"AS IS"** with no warranty of any kind. Flashing or running custom firmware (including custom boot splashes or extra downloaded cores) is done at your own risk — always back up your SD card and saves first.

No game ROMs, console BIOS/firmware files, proprietary stock OS files, or closed-source binaries are included. Piracy is not supported; please only use games and files you legally own. Not affiliated with or endorsed by Anbernic, Allwinner, Nintendo, Sony, or any other trademark holder.
