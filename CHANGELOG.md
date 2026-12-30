# Release notes

[Windows downloads](https://github.com/elliottn73/TrashCan/releases) · [Updating an installation](docs/SETUP.md#updating) · [Test results](docs/TESTING.md)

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
