# TrashCan

A Windows build kit for four regional PS3 releases, based on [ps3recomp](https://github.com/sp00nznet/ps3recomp). Use the launcher to build, configure and play the native Windows game from your own decrypted copy.

**[Download the Windows kit](https://github.com/elliottn73/TrashCan/releases/download/v0.5.0/TrashCan-0.5.0-win64.zip)** · [Release notes](CHANGELOG.md) · [Components and terms](THIRD_PARTY.md)

**The complete Windows kit works offline, including the first build.** It contains the development tools. Bring your own decrypted game files.

> The linked 0.5.0 download supports the US regional variant. Support for all four regional variants, regional assets and the file picker described below is in the development version.

## First launch

1. Extract the complete **TrashCan-0.5.0-win64.zip** to a short, writable folder such as `C:\Games\TrashCan`. Keep your original game files in a separate folder. The launcher is **TrashCanLauncher.exe** in current builds. The older 0.5.0 download calls it **TrashCan.exe**. The GitHub source archive is for developers.
2. Open **TrashCanLauncher.exe**. Drop your own legally obtained, decrypted game files onto the window. **Choose folder** and **Choose files** work too. If the executable or some data is elsewhere, use **Add folder** or **Add files**. **Clear selection** starts over without deleting anything. One regional variant is enough. Setup selects it automatically. If you provide several, choose a complete one as your base to enable **Build**. A regional variant marked **Needs EBOOT.elf** can still supply assets. Add its matching readable executable to use it as the base. Setup builds one native game and imports resources from the other regional variants. Select **Third-party notices** under **Local build** to read the bundled notices.
3. Check the **Base regional variant** notice before clicking **Build**. Changing the base later requires a local rebuild. Adding assets, sound and languages does not. The first build can take several minutes while the launcher prepares the tools, generates UI artwork and compiles the game.
4. Settings appear and the button changes to **Play TrashCan**. Use **F1** for the in-game menu by default. Reopen **TrashCanLauncher.exe** to play again. It starts the locally built game, `build-probe\TrashCan.exe`, with your selected settings.

## Game files

```text
NPUA80247/
  ICON0.PNG
  PARAM.SFO
  USRDIR/
    EBOOT.elf
    DATA_PACK/
      __Comp__/  (readable packs)
      __RAW__/   (save template and artwork)
```

This is the layout setup creates privately. You can supply a different arrangement.

| Regional variant | Title ID | Development status for retail 01.00 |
| --- | --- | --- |
| North America | NPUA80247 | Main development build |
| Europe and Australia | NPEA00122 | Native build reached the European language menu |
| Japan | NPJA00042 | Native preview displayed Japanese text and French controls |
| Asia | NPHA80058 | Native preview displayed English text and German controls |

**Any one of the four regional variants can be your base game.** You only need the executable from that copy. Setup uses its program and physics workers for the whole installation. The seven practice options, audio wait handling, and water and oil synchronization are available with every base. Japan and Asia remain experimental. Some western CPU optimizations are disabled for these releases. Short Stage 5 checks on one PC do not establish full gameplay, audio or performance parity.

- You can choose a parent with multiple regional variants, a title folder, USRDIR, DATA_PACK or individual files. Setup checks contents by size and SHA-256. It recognises readable EBOOT.elf or EBOOT.BIN, renamed files, extensionless packs and copies with extra suffixes. There is no need to rename or overwrite the original SDATs.
- Combine folders, loose files and archives. Standard unencrypted ZIPs support Store, Deflate, BZIP2 and LZMA. ZIPs can contain multiple games or two further levels of ZIPs. TAR, TAR.GZ, TAR.BZ2 and TAR.XZ also work. Extract 7z, RAR and disc images first.
- Keep simple byte splits together in the same folder. Setup recognises .66600, .001 and .part1 numbering and raw byte-split ZIPs. Multi-volume archives with their own per-volume headers need to be extracted first.
- A file can fill two slots only when the expected size and digest are identical. A matching filename alone is insufficient. Modified versions, demos, unreadable data and incomplete regional variants cannot be used to build the game. The setup log lists missing or unrecognised files under their expected names.
- Use a folder with the game data. Entire drives, very large collections, links inside folders and unsafe paths inside archives are excluded. Importing compressed archives or split files can require extra temporary disk space.

## Regional assets and language

The **Assets** tab lists each installed regional variant once, including its title ID. **Built from** shows the base game. The launcher always starts the same game executable. Changing either setting keeps the base game’s rules, item selection, physics and save folder. Settings save immediately and apply the next time you play.

- **Game assets** selects the preview, title graphics, compatible object visuals, scenery, ending artwork and matching sounds. US and European data share the same game archives. Asia includes Korean and Traditional Chinese logo choices with the matching icons.
- **UI and text language** selects menu labels, HUD, item names, result text, mission text and manual pages from your copies. US or European data unlocks all 16 options. Japanese and Asian copies alone offer Japanese, English, Korean and Traditional Chinese. Some translations are partial, especially Korean and Traditional Chinese. The game can still show its own language picker, agreements, system dialogs and network text. The launcher and PC settings are in English.
- **Reset to defaults** restores the base regional variant’s artwork and default language.

To add another regional variant, use **Choose folder** or **Choose files** on the Assets tab, or drop files there. Supply its **PARAM.SFO**, **ICON0.PNG** and readable **DATA_PACK** files. The launcher ignores extra executables during this step. Metadata and icons alone can provide a preview and select an existing title model. A western title on a Japanese or Asian base needs western game data.

For example, build from Japan, add European data and select French text. Switching Game assets between Japan and Europe keeps the French text and Japanese game logic. The launcher prepares a private runtime copy as needed and reuses it on subsequent launches. You can change either setting without rebuilding.

Setup reads the selected files and works from private copies. It can identify a PS3 package from its header. It cannot import encrypted packages, use RAP licences or run demos. No game, key, licence, generated game source, game executable or firmware is included. Game files and verification results stay on your PC.

## Local artwork

Setup renders the left panel from the supplied title meshes and textures. The high-resolution portrait is cached locally. A copy containing only icons and metadata falls back to its console icon.

Setup also generates **Enhanced** UI from your own splash screens, menus, labels, manuals and results. It runs entirely offline without AI credits or an account. It applies small edge corrections to recognised splash screens and fits lettering and symbols to matching labels. Other revisions and languages use the textures from your copy with a general upscaling filter. Some lettering uses standard Windows fonts when available. Edges and lettering can differ slightly from the hand-finished previews.

The kit includes processing instructions and no retail images or generated texture packs. You can switch back to **Original** artwork at any time.

The game shares identical textures among regional variants in the same kit folder. The first start with another language or asset set may take longer while the launcher prepares missing textures. The cache uses lossless compression. It grows with the number of different textures used.

## Audio

Sound follows **Game assets** when matching data is available. The game keeps the original scene’s cues, event timing and mixer. Only matching clips with the same stream format and size can be substituted. Across the four verified releases, all 347 named clips had identical audio wherever they matched. The Japanese and Asian title scenes use three additional drum clips. Selecting a logo does not add new scene events.

The kit includes a native ATRAC3 decoder through ps3recomp. The translated game mixer still controls voice timing, mixing and effects, with output through Windows audio. **Setup and gameplay require neither RPCS3 nor PS3 firmware.** There is no extra audio download or file to select.

The decoder was checked against 5,013 calls from a local US game replay. The overlapping PCM windows stayed aligned. Small differences in decoded sample values remain, and other scenes may exercise additional audio paths.

## System and setup

- Windows 10 22H2 or Windows 11 x64 with Windows PowerShell and .NET Framework 4.8.
- An x64 CPU with SSSE3 and SSE4.1. The game selects faster AVX2 and FMA paths on supported hardware.
- A Direct3D 12 driver supporting feature level 11_0 or higher.
- We recommend 8 GB free on the installation drive for one regional variant, including room for temporary setup files. Additional regional variants and languages can require more space.
- The win64 kit includes Python, LLVM-MinGW, CMake, Ninja, ps3recomp and the other portable dependencies. Setup verifies bundled archives against pinned SHA-256 digests before unpacking them.
- No Visual Studio, Windows SDK, Git, separate runtime installer or internet connection is needed. Keep the kit’s `tools/` folder for repairs and upgrades.

## What runs on the PC

The builder translates the main PowerPC program and supported SPU jobs to native code. The game renders through Direct3D 12 and keeps the original 30 Hz simulation. It can render additional poses between simulation updates. Compatibility code implements PS3 system services and graphics commands. The audio worker calls the native decoder directly. The launcher leaves the general fallback for interpreting dynamically loaded SPU instructions disabled.

This is a preview. Older hardware, sustained frame pacing, audio and rendering parity are still being evaluated. The game learns validated graphics pipeline descriptions and prepares them on subsequent launches. The first visit to a scene may still stutter.

## Updating and troubleshooting

- Close the game and launcher. Back up `.local\<TITLE_ID>\run\gamedata\dev_hdd0\home` if present and `.local\launcher.ini`. Extract the new win64 kit into the same directory and reopen it. Upgrading to this release requires one local rebuild. The launcher detects your existing game folder. Click **Build** to update the game. The new build ignores old SDK files and downloaded Microsoft packages.
- Run `TrashCanLauncher.exe --repair` to return to setup. To replace the base, supply a complete copy of the new regional variant including its readable executable, select it and rebuild. The new base uses its own save folder. If game verification fails, reselect your original decrypted files. If a bundled tool is missing or damaged, extract the complete win64 ZIP again. Setup never downloads replacement components.
- The setup log is `.local\setup.log`. Logs and build directories can contain private paths or translated instructions. **Do not post them in full.** Report your kit version, Windows build, CPU, GPU, driver, scene and a short redacted error description.

## Working on the project

Only release authors need to acquire build inputs. From a source checkout, run `python -B kit/portable.py` with Python 3.13 to prepare the pinned tool archives in `.cache`. Run `.\Build-Kit.ps1` to build the launcher, or `.\Build-Kit.ps1 -Package` to package a reviewed clean Git checkout. These authoring commands need internet access for any upstream archives missing from the cache. The end-user download includes the launcher with embedded scripts and Python, runtime sources, documentation and all archives listed in [the portable manifest](kit/portable.json). It omits the authoring downloader.

Project code and hook templates live in `src/`. The builder resolves references marked `@@LOCAL(...)` against a verified local translation. To compare a regional folder locally without importing or building it, run `.\.tools\python\python.exe -B kit\build.py "path-to-folder" --compare` after initial setup. This checks file matches against the supported retail releases. It cannot establish gameplay compatibility.

Keep `original/`, `.local/`, `.tools/`, `.cache/`, `probe/`, `ps3recomp/` and `build-probe/` private. Never share an installed directory, compiled game, game data, generated code or firmware. Submit independently written changes and synthetic test cases only.

TrashCan is an independent, unofficial project. It is unaffiliated with the original game's creators and publishers.
