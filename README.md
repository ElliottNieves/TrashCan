# TrashCan

A Windows build kit for four regional PS3 releases, based on [ps3recomp](https://github.com/sp00nznet/ps3recomp). Build a native x64 player from your own decrypted copy, then use the same launcher to configure and play it.

**[Download the Windows kit](https://github.com/elliottn73/TrashCan/releases/download/v0.5.0/TrashCan-0.5.0-win64.zip)** · [Release notes](CHANGELOG.md) · [Components and terms](THIRD_PARTY.md)

**The complete Windows kit works offline, including the first build.** It contains the development tools. Bring your own decrypted game files.

> The linked 0.5.0 download supports the US edition. Multi-edition builds and the file picker described below are in the development version.

## First launch

1. Extract the complete **TrashCan-0.5.0-win64.zip** to a short, writable folder such as `C:\Games\TrashCan`. Keep your original game files in a separate folder. The unsigned **TrashCan.exe** launcher is in the win64 download. The GitHub source archive is for developers.
2. Open **TrashCan.exe**. Drop your own legally obtained, decrypted game files onto the window. **Choose folder** and **Choose files** work too. If the executable or some data is elsewhere, use **Add folder** or **Add files**. **Clear selection** starts over without deleting anything. If several complete editions are available, select which one to build.
3. Click **Build**. The first build can take several minutes. Leave the window open while the launcher prepares the tools and compiles the game.
4. Settings appear and the button changes to **Play TrashCan**. Use **F1** for the in-game menu by default. Reopen **TrashCan.exe** to play again.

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

| Edition | Title ID | Development status for retail 01.00 |
| --- | --- | --- |
| North America | NPUA80247 | Main development build |
| Europe and Australia | NPEA00122 | Native build reached the European language menu |
| Japan | NPJA00042 | Native preview displayed Japanese text and French controls |
| Asia | NPHA80058 | Native preview displayed English text and German controls |

**You do not need a US copy to build a different edition.** All four players include the seven practice options, audio wait handling, and water and oil synchronization. Japan and Asia use their own translated workers. Their late stages, audio and sustained performance still need playtesting. Some western CPU optimizations remain disabled for these two releases.

- You can choose a parent with multiple editions, a title folder, USRDIR, DATA_PACK or individual files. Setup checks contents by size and SHA-256. It recognises readable EBOOT.elf or EBOOT.BIN, renamed files, extensionless packs and copies with extra suffixes. There is no need to rename or overwrite the original SDATs.
- Combine folders, loose files and archives. Standard unencrypted ZIPs support Store, Deflate, BZIP2 and LZMA. ZIPs can contain multiple games or two further levels of ZIPs. TAR, TAR.GZ, TAR.BZ2 and TAR.XZ also work. Extract 7z, RAR and disc images first.
- Keep simple byte splits together in the same folder. Setup recognises .66600, .001 and .part1 numbering and raw byte-split ZIPs. Multi-volume archives with their own per-volume headers need to be extracted first.
- A file can fill two slots only when the expected size and digest are identical. A matching filename alone is insufficient. Modified versions, demos, unreadable data and incomplete editions cannot build a player. The setup log lists missing or unrecognised files under their expected names.
- Use a folder with the game data. Entire drives, very large collections, links inside folders and unsafe paths inside archives are excluded. Importing compressed archives or split files can require extra temporary disk space.

## Gameplay, assets and language

Use **Assets → Choose folder** or **Choose files** after installation, or drop files on that tab. The selectors save immediately and apply in game on the next launch. To change the installed player, choose **Assets → Open setup**, select the edition and click **Build**. Closing setup before you build keeps the installed player.

- **Gameplay** selects the native player, game logic, audio and save folder for a complete edition. A new choice shows **Build and play** the first time. The launcher builds it offline and reuses it on later launches with this kit version. Artwork-only imports cannot supply gameplay. Item order can vary between runs of the same edition.
- **Game assets** changes the launcher preview and title treatment. With complete game data it also selects compatible regional object graphics, scenery and ending artwork. The USA and Europe share game archives. Asia includes separate Korean and Traditional Chinese title options when you supply the matching icons.
- **UI and text language** selects the menu labels, HUD, item names, result text, mission text and manual pages that your copies contain. A US or European data set unlocks all 16 options on any player. A standalone Japanese or Asian installation offers Japanese, English, Korean and Traditional Chinese. Coverage varies, especially for Korean and Traditional Chinese. Some prompts have no translated version. The game can still show its own initial language picker, agreement, system dialogs and network text. The launcher and PC settings are in English.
- **Default player** identifies the executable you built. Resetting Assets selects the installed player and its defaults. Changing artwork or language alone preserves the selected player, save folder and simulation.

For example, you can build the Japanese player, add European game files, select Japan under Game assets and choose French for the UI. Switch the artwork to Europe to change the title and object graphics while keeping those French labels.

A second edition can supply its **PARAM.SFO**, **ICON0.PNG** and all readable **DATA_PACK** files without a second executable. Metadata and icons alone can provide a preview and select an existing title model. A western title on a Japanese or Asian player needs western game data. The launcher builds a private runtime copy on the next Play and reuses it until your choices or available editions change.

Setup reads the selected files and works from private copies. It can identify a PS3 package from its header. It cannot import encrypted packages, use RAP licences or run demos. No game, key, licence, generated game source, game executable or firmware is included. Game files and verification results stay on your PC.

## Audio

The kit includes a native ATRAC3 decoder through ps3recomp. The translated game mixer still controls voice timing, mixing and effects, with output through Windows audio. **Setup and gameplay require neither RPCS3 nor PS3 firmware.** There is no extra audio download or file to select.

The decoder was checked against 5,013 calls from a local US game replay. The overlapping PCM windows stayed aligned. Small differences in decoded sample values remain, and other scenes may exercise additional audio paths.

## System and setup

- Windows 10 22H2 or Windows 11 x64 with Windows PowerShell and .NET Framework 4.8.
- An x64 CPU with SSSE3 and SSE4.1. The same player selects faster AVX2 and FMA paths on supported hardware.
- A Direct3D 12 driver supporting feature level 11_0 or higher.
- Allow 20 GB free during setup. The win64 kit includes Python, LLVM-MinGW, CMake, Ninja, ps3recomp and the other portable dependencies. Setup verifies bundled archives against pinned SHA-256 digests before unpacking them.
- No Visual Studio, Windows SDK, Git, separate runtime installer or internet connection is needed. Keep the kit’s `tools/` folder for repairs and upgrades.

## What runs on the PC

The builder translates the main PowerPC program and supported SPU jobs to native code. The player renders through Direct3D 12 and keeps the original 30 Hz simulation. It can render additional poses between simulation updates. Compatibility code implements PS3 system services and graphics commands. The audio worker calls the native decoder directly. The launcher leaves the general fallback for interpreting dynamically loaded SPU instructions disabled.

This is a preview. Older hardware, sustained frame pacing, audio and rendering parity are still being evaluated. The player learns validated graphics pipeline descriptions and prepares them on subsequent launches. The first visit to a scene may still stutter. The kit uses your original artwork. Replacement artwork and prompt packs are excluded.

## Updating and troubleshooting

- Close the player and launcher. Back up `.local\<TITLE_ID>\run\gamedata\dev_hdd0\home` if present and `.local\launcher.ini`. Extract the new win64 kit into the same directory and reopen it. Upgrading to this release requires one local rebuild. The launcher detects your existing game folder. Click **Build** to replace the old player. The new build ignores old SDK files and downloaded Microsoft packages.
- Run `TrashCan.exe --repair` to return to setup. If game verification fails, reselect your original decrypted files. If a bundled tool is missing or damaged, extract the complete win64 ZIP again. Setup never downloads replacement components.
- The setup log is `.local\setup.log`. Logs and build directories can contain private paths or translated instructions. **Do not post them in full.** Report your kit version, Windows build, CPU, GPU, driver, scene and a short redacted error description.

## Working on the project

Only release authors need to acquire build inputs. From a source checkout, run `python -B kit/portable.py` with Python 3.13 to prepare the pinned tool archives in `.cache`. Run `.\Build-Kit.ps1` to build the launcher, or `.\Build-Kit.ps1 -Package` to package a reviewed clean Git checkout. These authoring commands need internet access for any upstream archives missing from the cache. The end-user download includes the launcher with embedded scripts and Python, runtime sources, documentation and all archives listed in [the portable manifest](kit/portable.json). It omits the authoring downloader.

Project code and hook templates live in `src/`. The builder resolves references marked `@@LOCAL(...)` against a verified local translation. To compare a regional folder locally without importing or building it, run `.\.tools\python\python.exe -B kit\build.py "path-to-folder" --compare` after initial setup. This checks file matches against the US release. It cannot establish gameplay compatibility.

Keep `original/`, `.local/`, `.tools/`, `.cache/`, `probe/`, `ps3recomp/` and `build-probe/` private. Never share an installed directory, generated player, game data, generated code or firmware. Submit independently written changes and synthetic test cases only.

TrashCan is an independent, unofficial project. It is unaffiliated with the original game's creators and publishers.
