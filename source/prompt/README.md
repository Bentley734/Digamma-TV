# Digamma TV 0.1.6 prompt and gameplay display

This release reuses the 0.1.5 prompt binary. The updated player and TV receiver handle Shared TV controls.

**A** plays Digamma and **X** opens Plex6 near a compatible TV, standing or seated. When both apps are available and the receiver handles X, VISE shows one native A action labeled `[X] Watch Plex6  /  Play Digamma`. This keeps both choices visible when a couch interaction leaves room for only one action. Without that agreement, Digamma shows only **Play Digamma** and Plex6 retains its own prompt.

This Windows x64 VISE plugin targets game build 1.0.2.1. The [TV receiver](../receiver/DIGAMMA.md) decides proximity, eligibility, launch and controller ownership. The plugin updates the native prompt and draws the optional anti-ghosting pass on the VISE tick.

The plugin checks XInput while the prompt is registered and eligible. This covers a seated interaction that consumes the game's context action. The fallback requires the game in the foreground, a neutral controller followed by A alone, a centered left stick and released triggers. It resets when the prompt closes or the controller disconnects. The native and controller paths publish one selection to the same mailbox. The VISE log records which path fired. The receiver handles the equivalent X fallback for Plex6.

## Build and check

Use an x64 Visual Studio C++ developer prompt, with Python 3 for tests.

```bat
build.cmd test
python -I test_prompt.py
```

To check coexistence, add `--plex path\to\Plex6TV.asi` to the Python command. The fixture loads the two plugins in the same isolated process. Offline checks cover the old mailbox, a combined prompt and the transition back to separate prompts. They verify the exact label and action, reject duplicate registrations and check that X cannot launch Digamma. The tests also cover unsupported game builds, short API tables, stale or future timestamps, selection carry-in, menu and phone suppression, invalidated prompts, reselection timeout and shutdown. Physical controller behavior and prompt layout still require an in-game check.

The controller test simulates a connected pad on a nonzero slot with no native A event. It also exercises held buttons, movement, chords, foreground loss, disconnect and reconnect, occupancy and duplicate reports. Only install `build\DigammaTV.asi`. Both `build\test\vise_core.dll` and the simulated controller build `build\test\DigammaTV.asi` are for offline tests only.

## Receiver contract

The shared memory name is `Local\Digamma.TV.2.<PID>`, where PID is the decimal game process ID. The first three aligned unsigned 64-bit fields use Windows GetTickCount64 milliseconds. New mappings have an eight-byte extension containing two 32-bit fields. A successful 32-byte view can also refer to an older page-rounded mapping. The receiver must check the magic before using the flag. The plugin uses only the original 24-byte prefix if another process or component still holds the old mapping.

| Offset | Meaning |
| --- | --- |
| 0 | The receiver publishes the last eligible tick, or zero to withdraw. Eligibility expires after 800 ms. |
| 8 | VISE publishes a selection time. The receiver consumes this field once, rechecks eligibility and clears it. |
| 16 | VISE reports the end of a 300 ms hold while a phone, native overlay or menu is active. |
| 24 | VISE advertises `0x31504744` (`DGP1`) when ready and clears it at shutdown. |
| 28 | The receiver writes 1 when it owns X and suppresses the separate Plex6 prompt. Other values select the standalone A prompt. |

Gameplay uses a separate mapping named `Local\Digamma.Motion.1.<PID>`. A 64-byte header holds the lock, lease timestamp, sequence, dimensions and normalized center and size. Opaque RGBA pixels follow, up to 960 × 540. The receiver can withdraw the pass by clearing the lease. Leases expire after 125 ms. Each module calls its own host API on its own scheduler.

The plugin rotates eight named VISE pictures and primes each upload for one tick before drawing it over the projected glass. The native TV stays active if the pass is unavailable. The offline fixture checks rotation, placement, stale frames, lock contention, menu transitions and texture cleanup. Confirm actual sightlines and motion in game.

The plugin and offline fixture derive from [Plex6TV 0.2.10](https://github.com/Bentley734/Plex6/tree/v0.2.15/source/prompt) under GPL-3.0-or-later. Included VISE SDK headers are by letilav0 under the MIT license in [sdk/LICENSE](sdk/LICENSE).
