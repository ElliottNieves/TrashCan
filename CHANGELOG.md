# Release notes

[Windows downloads](https://github.com/elliottn73/TrashCan/releases) · [Updating an installation](docs/SETUP.md#updating) · [Test results](docs/TESTING.md)

## 0.6.3 · Windows preview

[Download 0.6.3](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3)

This update adds sound controls, an option to quit from the game and a way to report a problem as soon as you see it. I’ve also been working on loading times and the framerate when the bin gets crowded.

- Added separate volume controls for music, sound effects and the whole game. You can change them in the launcher or while playing.
- Added **Quit game** to Settings and a shortcut you can change in Controls. The default is Alt+F4.
- Added **Report a bug or performance issue** to Settings. You can review the diagnostics and add an optional note. When the service is online, **Send report** queues a public GitHub issue. No account needed. [Check availability](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3). [What gets sent](docs/TESTING.md#reporting-from-the-game)
- On graphics cards with enough free memory, the game prepares common render targets before the title screen.
- The launcher can reuse unchanged parts of the last build when you update. Setup also compiles the shaders it can find in your copy of the game.
- Generating Enhanced artwork takes less time. The game keeps the instruction pages and menu images ready for longer when there’s enough video memory.
- Controller discovery and vibration no longer hold up input reads. There are also CPU improvements for loading and physics, including older processors without AVX2.
- The Japanese and Asian versions spend less CPU time polling for physics work. Setup now prepares a shader used as Stage 1 opens in the Japanese version.
- The game reuses memory from old scenes when the texture cache fills up. It also prepares more menu images ahead of time and uploads some large images in a single pass.
- Added support for the RecompLauncher setup and play commands. Testing in the RecompLauncher app is still pending.

**Updating from 0.6.2** requires a rebuild. [Back up your saves](docs/SETUP.md#updating), extract the ZIP over the existing installation and open `TrashCanLauncher.exe`. You can use the game files you already imported.

There’s still a noticeable hitch going into Stage 1. The sustained slowdowns reported on the Ryzen 7 5800X still need checking on that CPU. See the [test results](docs/TESTING.md).

## 0.6.2 · Windows preview

[Download 0.6.2](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.2)

This update is mostly about performance, particularly when opening menus, turning through the instruction pages and getting to the Game Over screen.

- The game loads more of the menu, HUD and Game Over artwork ahead of time. The Settings menu now redraws just the parts that change.
- Setup prepares shaders from your copy of the game. The game compiles more of them at startup to reduce hitches the first time an effect appears.
- At 1440p the game now renders internally at 2880 × 1620 instead of 4K. The image still fits the same 16:9 frame. 4K output is unchanged.
- The CPU does less work on repeated draws, texture uploads and physics calculations. The original 30 Hz simulation and game rules are unchanged.
- There are also fixes for audio device resets between menus and for turning through instruction pages quickly.

**Updating from 0.6.1** requires a rebuild. [Back up your saves](docs/SETUP.md#updating), extract the ZIP over your existing installation and build again with the same base region.

**Still a work in progress.** Loading a stage can still cause a noticeable pause. The menu and Game Over changes haven’t been checked on the Ryzen 7 5800X that had the original slowdown. [Test results and known issues](docs/TESTING.md#062-checks)

## 0.6.1 · Windows preview

[Download 0.6.1](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.1)

- Choose the output resolution from a single list. The game and interface always fit a centred 16:9 frame, with black bars where needed.
- Reduce stalls on systems with four logical processors by letting workers sleep when another thread owns the shared reservation lock.
- Reduce CPU work on repeated draws by reusing matching shader and render-state calculations and checking the previous graphics pipeline first.
- Learn startup pipelines separately for all four base regions. Scan recent logs in blocks and keep routine task and loading messages out of normal play logs.
- Avoid reserving a second SPU context on the stack when a reusable context is available. Physics calculations and the 30 Hz game clock are unchanged.

## Earlier changes

### Setup and regional variants

- Start `TrashCanLauncher.exe` to build and play. The compiled game is now `TrashCan.exe`.
- Add folders, individual files, ZIPs or TAR archives together. Setup recognises supported renamed packs and numbered splits, and lists any missing files.
- Choose a base when several complete regional variants are available. Setup selects a single complete variant automatically.
- Build one game from the selected base. Add compatible artwork, sounds and languages later without rebuilding. The base determines gameplay and physics.
- Preview the selected regional artwork in the launcher. Choose menu language separately from visuals and sounds. System fonts cover missing Japanese, Korean and Chinese glyphs.
- The European and Australian release is supported. Japanese and Asian builds remain experimental. See [regional coverage](docs/TESTING.md).

### Saves and practice options

- Create and switch between named save slots. Each launch backs up the active slot. Restore a backup into a separate slot.
- Export raw regional save records. These files need additional processing before use on a PS3. See [save and export limits](docs/SETUP.md#saves-and-backups).
- **Weak objects** replaces Break on landing and fixes breakable objects surviving soft landings.
- **Dry decomposition** prevents decomposition balls from igniting and cools burning balls when enabled. **Persistent fire** still applies to the surrounding pile.

### Graphics, audio and timing

- Generate enhanced splash screens, lettering, menu prompts and results locally. The compressed cache shares matching artwork across languages and variants.
- Keep the original 30 Hz simulation clock independent of how often the game checks the display refresh.
- Smooth Stage 6 character animation in Japanese and Asian builds. Improve the timing of intermediate poses during gameplay.
- Accelerate supported water, oil and other SPU calculations on Japanese and Asian builds. The same executable includes SSE4.1 and AVX2 paths.
- Improve intro timing, temporary space for texture uploads and handling of audio waits.

### Verification and support

The kit includes a narrower selection of upstream framework files, tools and notices. See [build verification](docs/BUILDING.md), [runtime documentation](docs/TECHNICAL.md) and the [bug report form](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml).
