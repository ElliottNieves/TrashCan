# Release notes

## 0.6.0 · Windows preview

[Download](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.0) · [Upgrade and saves](docs/SETUP.md#updating) · [What was tested](docs/TESTING.md)

- Add a Saves tab with named slots, automatic pre-play backups, restore to a fresh slot and export of a raw record for each region. A raw record cannot be used directly on PS3.
- Publish source and tool verification steps, a guide to the runtime, an issue form and the limitations of each test.
- Narrow the upstream source archive to framework code, build tools, notices and credits.

- Dry decomposition keeps decomposition balls from catching fire and cools burning balls when enabled. Persistent fire still works on the surrounding pile.
- Rename the launcher to TrashCanLauncher.exe and the native game to TrashCan.exe.
- Rename Break on landing to Weak objects and fix breakable items surviving soft landings. Update the descriptions for Unlimited drops and Dry decomposition.
- Show base details after identifying game files and select a single regional variant automatically.
- Keep the 30 Hz gameplay clock steady on fast PCs by counting display refreshes independently of how often the game checks the clock.
- Smooth Stage 6 character animation in the Japanese and Asian regional variants. Give the renderer more time to deliver intermediate poses during gameplay.
- Accelerate Japanese and Asian grid, water, oil and SPU worker calculations with checked SSE4.1 and AVX2 paths in the same game executable.
- Improve Enhanced splash screens, title lettering, menu prompts and results. Fit recognised graphics to the local source and preserve scanlines on textured panels.
- Apply the same corrections to identical textures across languages. Allow temporary upload space when multiple high-resolution screens load together.
- Ask which regional variant to build when a scan finds several. Show which copies need a readable executable or other missing files.
- Show the selected base and rebuild warning before compiling. List installed regional variants and mark the base on the Assets tab.
- Render high-resolution launcher portraits locally from the supplied title scenes. Generate Enhanced UI textures offline and share the compressed cache across regional variants and languages.
- Build one native game from any supported regional variant. Add regional assets later without another executable or rebuild. The base sets the rules and physics. The active PC slot holds progress.
- Select compatible title graphics, scenery, object art and matching sounds independently of UI language. The launcher previews the supplied artwork, including the extra Asian logo choices.
- Use translations for menus, descriptions and manual pages where available. Add system font fallback for Japanese, Korean and Chinese glyphs. Keep local item identities and result table sizes.
- Support European builds and experimental Japanese and Asian profiles. Add regional rendering and liquid job fixes, practice controls, intro timing and audio wait handling.
- Combine folders, loose files, ZIPs and TAR archives in any order. Handle renamed and extensionless packs, numbered byte splits, multi-edition previews, selection reset and missing-file reports.

## 0.5.0

- An original blue trash-can icon identifies the launcher and game.
- Select multiple game folders or ZIPs during setup. The Assets tab shows the installed editions and previews the selected edition using local artwork.
- Choose the requested game language separately. The game determines which translations are available.
- The verified US 01.00 executable and game data remain the compatibility baseline. Regional builds with different data require further testing.
- The Windows kit includes the offline build tools and native audio support. Rebuild once after upgrading.
