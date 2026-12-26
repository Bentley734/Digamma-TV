# Digamma TV 0.1.6 player build

This release adds a picture preview in the library, native 1:1 scaling and a Shared TV tab. Build and install the matching receiver as well as the player. The tab appears when the focused receiver advertises PTV1. Older receivers keep the two local tabs.

The combined TV prompt
is implemented in the [VISE plugin](../prompt/README.md) and
[shared receiver](../receiver/DIGAMMA.md). For installation and restore
order, see the [release guide](../../README.md#install-or-upgrade).

Build on Windows x64 from the
[Digamma-PC 0.5.4 source tree](https://github.com/Bentley734/Digamma-PC/tree/v0.5.4).
Use this source version even if your desktop library is on 0.5.5. The
player links its six built-in systems and its support for Windows libretro
cores. It uses the same cartridge index, native audio output, state format
and battery handling as Digamma-PC.

1. In the Digamma source root, follow the Digamma-PC build instructions.
   Run `python build_pc.py --desktop` to build the native library and
   `python build_pc.py --test` to create the original test cartridges.
   To test the preferred cores, install the complete five-DLL bundle in
   `build\pc\Digamma\cores` in that source tree.
2. From the TV player source directory, run the following in PowerShell.

```powershell
.\build.ps1 -DigammaRoot 'D:\path\to\Digamma' -Test
```

The script expects LLVM-MinGW under the Digamma tree at
`build\toolchain\bin`. Use `-Compiler` to provide an alternate full path to
`x86_64-w64-mingw32-clang.exe`. The matching windres must be beside it.

The output is `build\DigammaTV.exe`. The script embeds the menu resources
and compiles a private copy of `pc\retro.c` that directs core-managed saves
to the TV profile. The private copy includes `tv_core_options.h` to disable
mGBA interframe blending, Genesis Plus GX LCD filtering and bsnes blur when
the core advertises an off value. The source checkout and desktop player
remain untouched. The six systems share one window and display case.
The player draws the selected console from a transparent sprite sheet.
The library and settings share the supplied transparent gold 6 wordmark
embedded as resource 203 from `layouts/wordmark.png`.

## Tests

The player tests exercise all 13 shared controls, focus loss and separation
from local picture preferences. To test the shared controls independently
of emulation, set `$Compiler` to the same x64 compiler path and run these
commands from the player source directory after building the player.

```powershell
& $Compiler -std=gnu11 -O2 -Wall -Wextra checks/shared-tv.c -o build/shared-tv.exe
if ($LASTEXITCODE -eq 0) { .\build\shared-tv.exe }
```

Each run creates a fresh test directory under the output folder. It checks
input mapping, frame geometry, PCM delivery, pause, state save and reload,
resume, focus expiry and VSRF publication using generated homebrew. Tests
also cover settings migration, tab resets, picture filters, manual slots
and the per-frame anti-ghosting flag. The integration test launches the
real player against a temporary host, verifies
the first frame and idle heartbeat, rejects a duplicate producer and checks
clean shutdown on both TV disconnect and host exit. It does not launch the
game, use real cartridges or send sound to a device.

## Runtime

The release installer puts the player beside Digamma-PC in the runner's
`mods\Digamma-Desktop` directory. Select **Play Digamma** with **A** near
a compatible TV while standing or seated. **X** opens Plex6 instead.
The matching receiver starts Digamma with
`--tv <runner-pid>`. No desktop window or keyboard launcher is needed.
Cartridges come from `roms`. The player uses the optional local `cores` and
`system` directories and keeps its state in `TV\saves`, `TV\states` and
`TV\volume.bin`. Press X in the library to toggle between cartridge labels
and box art. The selection is saved as `TV\boxart.bin`. Start restarts the
selected game if Quick Resume is available. A plays or resumes as usual.
The desktop player's saves and preferences are separate.

Press **LT** in the library to open Settings. During play, press **LT** and
choose **Settings** in Game Tools. **LB / RB** switch between Emulation,
Picture and Shared TV. Up and Down select rows, Left and Right adjust
values, and **B** returns. A reset requires two **A** presses and affects
just that local tab. The receiver saves Shared TV changes for both apps.
The player saves local options in `TV\settings.bin`. Manual slots 1 through 3
are separate from Quick Resume. Core preference applies on a fresh start.

One producer owns `digamma_tv.shm` in the runner's directory. The VSRF
transport derives from Plex6. Each frame contains 960 × 540 opaque BGRA
pixels. At byte 192 the tag is `DGTV`, mode at 216 is zero, and request 2 at
220 hands control back to the TV receiver. Only a visible, focused TV with
a recent reader heartbeat and the runner in the foreground can read input.
Losing that focus pauses emulation and flushes pending audio and saves.

The 32-bit words at offsets 224, 228 and 232 correspond to the three
VSRF frame slots. Each flag travels with its frame and requests the
[VISE gameplay pass](../prompt/README.md#receiver-contract) only while
running, focused and using Anti-ghosting. The option defaults to On.
