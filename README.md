# Digamma TV 0.1.6

Play your Digamma-PC games on compatible TVs in Vodka Continued. Browse Game Boy, Game Boy Color, Game Boy Advance, NES, SNES and Genesis titles with a controller. The TV uses your existing library and keeps its own saves, Quick Resume and settings.

**[Download Digamma-TV-0.1.6.zip for Windows x64](https://github.com/Bentley734/Digamma-TV/releases/tag/v0.1.6)**. Choose the release ZIP containing `Install.cmd` and `payload`. GitHub's automatic source archives omit the compiled mod.

**New in 0.1.6** — Preview picture changes on a color chart in the library or on a paused game. Adjust all 13 shared TV controls without leaving Digamma.

![Game Boy library on the TV](docs/GB.png)

[Picture preview](docs/picture.png) · [Shared TV controls](docs/shared-tv.png)

## Requirements

- Vodka Continued **1.1.1** for Windows x64 in `%LOCALAPPDATA%\vodka-continued`, native mods enabled, game build **1.0.2.1** and an XInput-compatible controller.
- [VISE 0.9.8](https://github.com/letilav0/VISE/releases/tag/v0.9.8) with `vise_core.dll` beside the runner and [VIper 0.3.12](https://github.com/viper-community/viper/releases/tag/v0.3.12) in **portable** mode. Setup checks `mods\viper_asi.dll` and `mods\viper\core\viper_core.dll`. Shared and custom VIper paths are unsupported.
- [Plex6 0.2.19](https://github.com/Bentley734/Plex6/releases/tag/v0.2.19) supplies the shared receiver and Plex6 prompt. Existing 0.2.15 and 0.2.16 installations are also supported. See the upgrade order below before updating either mod.
- [Digamma-PC 0.5.5](https://github.com/Bentley734/Digamma-PC/releases/tag/v0.5.5) or [0.5.4](https://github.com/Bentley734/Digamma-PC/releases/tag/v0.5.4) and your own games. No ROMs, downloaded game art, optional core DLLs, saves or account data are included.

## Install or upgrade

Close the game, Plex6 and both Digamma players. Keep the extracted folders and backups for restore.

1. **Check your library.** In the runner's `mods\Digamma-Desktop` folder, look for `Digamma.exe` and a `roms` folder. If Game DeVIce already put your desktop player there, keep it. For a fresh install, copy the contents of the Digamma-PC folder containing `Digamma.exe` into `mods\Digamma-Desktop`. Keep its subfolders together. Put extracted games in system folders such as `roms\GBA`.
2. **Choose the install order.** For a new setup, install Plex6 0.2.19 first. If you already have both apps, upgrade **Digamma TV to 0.1.6 first**, then upgrade Plex6. Keep your backups in place.
3. **Extract the entire Digamma TV ZIP** to a short local path. Run **Check.cmd** to verify dependencies and review the file plan. Then run **Install.cmd**. If setup reports an unrecognized file, check the installed versions before proceeding. Avoid copying individual DLLs over an existing installation.

Setup installs `mods\Digamma-Desktop\DigammaTV.exe` and `plugins\DigammaTV.asi`. It keeps the matching receiver supplied by Plex6 0.2.19. On older setups, it backs up the original receiver and installs the shared one at `mods\viper\mods\viper_in_game_tv.dll`. Upgrades verify the previous installation, preserve the original backup and archive replaced files. Your VIper configuration and Plex6 prompt stay in place.

## On the TV

Stand or sit near a compatible TV and face the screen. Close the phone and any open menus. When both apps are available, look for the single action **`[X] Watch Plex6  /  Play Digamma`** with the game's **A** button beside it.

- **A** starts Digamma in TV view or returns to a paused game.
- **X** opens Plex6. The same buttons apply if the game shows separate actions.

If a couch interaction takes the game's button press, release movement, triggers and other buttons. Tap **A** or **X** once after the prompt appears. Both apps can read a fresh press directly while the prompt is active.

At Jason's living room TV the options can appear immediately, even while nearby objects are loading. The receiver verifies the actual TV when you select an option. Elsewhere, known TVs become available as soon as the receiver finds them. Some screens need an additional check for their display material.

If there are several TVs, look directly at the one you want. The receiver checks proximity and line of sight from nearby seats and standing positions. Decorative screens without a compatible material may be unavailable.

| In the library | Action |
| --- | --- |
| Up / Down | Browse games |
| Left / Right | Jump five entries |
| LB / RB | Change system, including All systems |
| A | Play or resume |
| Start | Restart a game that offers Resume |
| X | Switch between cartridge labels and box art |
| Y | Refresh the library |
| LT | Open Settings |
| B | Exit Digamma |

While playing, use **LT** for Game Tools. Choose Resume, Save state, Load state, Volume, Settings, Game library or Exit Digamma. Use Left / Right on Volume and confirm save replacement or loading with A. X remains a game button during play.

Tap **L3** by itself to return to the room. Digamma pauses and releases the controller. Select **Play Digamma** again to return. The TV uses one active source at a time. When switching apps, wait for the new picture before making another selection.

## Settings

Press **LT** in the library, or **LT** and then **Settings** during a game. Switch tabs with **LB / RB**. Use Up / Down to select a row, Left / Right or **A** to change it and **B** to go back. Reset in Picture or Emulation asks for confirmation and affects only that tab.

- **Emulation** controls volume, speed, A/B swap, auto-save, core choice, anti-ghosting and manual slots 1–3. Quick Resume has its own slot and saves by default every 30 seconds and on pause. Audio plays at normal speed only. Core changes apply to a fresh start. A resumed game keeps its saved core.
- **Picture** controls scaling, scanlines, brightness, contrast, saturation, gamma and temperature. Preview your changes on a color chart and grayscale ramp in the library or on the current frame while paused. These settings only affect Digamma. **Fit** preserves the previous Native behavior. The new **Native** setting uses one TV pixel per game pixel when the frame fits.
- **Shared TV** changes the receiver used by both Digamma and Plex6. Adjust exposure, glow, brightness, texture resolution, target FPS, picture-in-picture, focus zoom, behavior behind menus, back visibility, TV locking, power-on behavior, aspect ratio and CRT scanlines. The tab appears when Digamma controls the receiver. The TV frame rate target leaves game speed unchanged.

![Calibrating a Genesis picture in the library](docs/picture.png)

**Anti-ghosting** starts on. During a clear close-up, VISE draws the game frame over the TV glass after the game's temporal filtering. If the receiver detects an obstruction, it switches to the in-world TV picture so the object stays visible. Room view and menus also use the in-world picture. Set Anti-ghosting to Off to use that picture throughout gameplay. Motion trails can still appear on the in-world picture. The anti-ghosting view uses shared brightness, aspect ratio and CRT scanlines. Exposure, glow and texture resolution affect the physical screen only.

## Library and pictures

Everything below is relative to `%LOCALAPPDATA%\vodka-continued\mods\Digamma-Desktop`. The TV indexes up to 256 cartridges under `roms`. All six systems share the same sunset window, glass case and counter. Only the hardware inside the case changes with the selected system. GB and GBC share a gray cartridge shell.

Use the same filename as the cartridge, replacing its extension. For example, `roms\GBA\Neon Harbor.gba` can use `labels\GBA\Neon Harbor.png` for its sticker and `covers\GBA\Neon Harbor.png` for its box. Supported folders are GB, GBC, GBA, NES, SNES and Genesis. The player also checks the root of each artwork directory after the system subfolder. PNG, JPG and JPEG up to 8 MiB, 8192 pixels per side and 16 megapixels are supported.

Press X to store your preferred view. If that image is missing or invalid, the other view appears automatically for that game. If both are missing, Digamma draws a custom title label. ROM hacks can use their own images. The player does no network lookups.

For a complete cartridge photo, a neighboring file like `Neon Harbor.png.rect` can specify the sticker in source pixels. Its contents are four space-separated integers giving left, top, width and height. When replacing a cached photo with a ready-to-use sticker, move its matching .rect file out of the folder.

TV battery saves, states, settings, volume and preferred view live under `TV`. Desktop saves stay separate. If Quick Resume needs a missing core, restore that core in the desktop player's `cores` folder or use **Start** to restart the game.

## Restore

Close the game and players. Keep `%LOCALAPPDATA%\DigammaTV\backups\before-DigammaTV` intact. Run the restore scripts in reverse installation order.

| Installation order | How to remove Digamma TV |
| --- | --- |
| Plex6 first, then Digamma TV | Run Digamma TV **Restore.cmd**. Setup keeps or restores the matching Plex6 receiver. |
| Digamma TV installed before a Plex6 upgrade | Run **Restore previous setup.cmd** for each later Plex6 upgrade, newest first. Then run Digamma TV **Restore.cmd**. You can reinstall the latest Plex6 afterward. |

Restore archives the Digamma TV player and prompt. It keeps your games, artwork, saves and TV profile. If another mod has changed a managed file, setup stops to protect it.

## Source and credits

See the [player build guide](source/player/BUILD.md), [prompt](source/prompt/README.md) and [receiver](source/receiver/DIGAMMA.md) for source and offline checks. The player builds against [Digamma-PC 0.5.4](https://github.com/Bentley734/Digamma-PC/tree/v0.5.4). Digamma TV uses the Plex6 and VIper TV integration. [Vice Advanced](https://gta6-mods.fr/en/vice-advanced-gba-emulator-for-tv-and-mobile-pt-br-1-0-beta/) inspired the projected gameplay display.

See [LICENSE](LICENSE) and the [third-party notices](licenses/) for licensing details. The receiver startup log still shows the previous version numbers. Use **Check.cmd** and the DLL checksum to identify this build. Offline tests cannot verify every TV model, couch prompt or physical controller in game.
