# Game files, regions and recovery

[Quick start](../README.md#install) · [Saves and backups](#saves-and-backups) · [Troubleshooting](#troubleshooting)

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
| Japan | NPJA00042 | Experimental • Japanese text and French controls observed |
| Asia | NPHA80058 | Experimental • English text and German controls observed |

**Any one of the four regional variants can be your base game.** You only need the executable from that copy. Setup uses its program and physics workers for the whole installation. The seven practice options and regional CPU optimisations are available with all four bases. Short tests on one PC cannot establish full physics, audio or performance parity. See the [test matrix](TESTING.md) before choosing.

- You can choose a parent with multiple regional variants, a title folder, USRDIR, DATA_PACK or individual files. Setup checks contents by size and SHA-256. It recognises readable EBOOT.elf or EBOOT.BIN, renamed files, extensionless packs and copies with extra suffixes. There is no need to rename or overwrite the original SDATs.
- Combine folders, loose files and archives. Standard unencrypted ZIPs support Store, Deflate, BZIP2 and LZMA. ZIPs can contain multiple games or two further levels of ZIPs. TAR, TAR.GZ, TAR.BZ2 and TAR.XZ also work. Extract 7z, RAR and disc images first.
- Keep simple byte splits together in the same folder. Setup recognises .66600, .001 and .part1 numbering and raw byte-split ZIPs. Multi-volume archives with their own per-volume headers need to be extracted first.
- A file can fill two slots only when the expected size and digest are identical. A matching filename alone is insufficient. Modified versions, demos, unreadable data and incomplete regional variants cannot be used to build the game. The setup log lists missing or unrecognised files under their expected names.
- Use a folder with the game data. Entire drives, very large collections, links inside folders and unsafe paths inside archives are excluded. Importing compressed archives or split files can require extra temporary disk space.

## Regional assets and language

The **Assets** tab lists each installed regional variant once, including its title ID. **Built from** shows the base game. The launcher always starts the same game executable. Changing either setting keeps the base gameâ€™s rules, item selection, physics and save folder. Settings save immediately and apply the next time you play.

- **Game assets** selects the preview, title graphics, compatible object visuals, scenery, ending artwork and matching sounds. US and European data share the same game archives. Asia includes Korean and Traditional Chinese logo choices with the matching icons.
- **UI and text language** selects menu labels, HUD, item names, result text, mission text and manual pages from your copies. US or European data unlocks all 16 options. Japanese and Asian copies alone offer Japanese, English, Korean and Traditional Chinese. Some translations are partial, especially Korean and Traditional Chinese. The game can still show its own language picker, agreements, system dialogs and network text. The launcher and PC settings are in English.
- **Reset to defaults** restores the base regional variantâ€™s artwork and default language.

To add another regional variant, use **Choose folder** or **Choose files** on the Assets tab, or drop files there. Supply its **PARAM.SFO**, **ICON0.PNG** and readable **DATA_PACK** files. The launcher ignores extra executables during this step. Metadata and icons alone can provide a preview and select an existing title model. A western title on a Japanese or Asian base needs western game data.

For example, build from Japan, add European data and select French text. Switching Game assets between Japan and Europe keeps the French text and Japanese game logic. The launcher prepares a private runtime copy as needed and reuses it on subsequent launches. You can change either setting without rebuilding.

Setup reads the selected files and works from private copies. It can identify a PS3 package from its header. It cannot import encrypted packages, use RAP licences or run demos. No game, key, licence, generated game source, game executable or firmware is included. Game files and verification results stay on your PC.

## Local artwork

Setup renders the left panel from the supplied title meshes and textures. The high-resolution portrait is cached locally. A copy containing only icons and metadata falls back to its console icon.

Setup also generates **Enhanced** UI from your own splash screens, menus, labels, manuals and results. It runs entirely offline without AI credits or an account. It applies small edge corrections to recognised splash screens and fits lettering and symbols to matching labels. Other revisions and languages use the textures from your copy with a general upscaling filter. Some lettering uses standard Windows fonts when available. Edges and lettering can differ slightly from the hand-finished previews.

The kit includes processing instructions and no retail images or generated texture packs. You can switch back to **Original** artwork at any time.

The game shares identical textures among regional variants in the same kit folder. The first start with another language or asset set may take longer while the launcher prepares missing textures. The cache uses lossless compression. It grows with the number of different textures used.

## Audio

Sound follows **Game assets** when matching data is available. The game keeps the original sceneâ€™s cues, event timing and mixer. Only matching clips with the same stream format and size can be substituted. Across the four verified releases, all 347 named clips had identical audio wherever they matched. The Japanese and Asian title scenes use three additional drum clips. Selecting a logo does not add new scene events.

The kit includes a native ATRAC3 decoder through ps3recomp. The translated game mixer still controls voice timing, mixing and effects, with output through Windows audio. **Setup and gameplay require neither RPCS3 nor PS3 firmware.** There is no extra audio download or file to select.

The decoder was checked against 5,013 calls from a local US game replay. The overlapping PCM windows stayed aligned. Small differences in decoded sample values remain, and other scenes may exercise additional audio paths.

## Saves and backups

Close the game and open **Saves** in the launcher. Each slot holds one autosave. Changing art or language leaves that slot selected.

| Goal | In Saves |
| --- | --- |
| Start fresh | Enter a new name and choose **Create**. The new slot becomes active immediately. |
| Switch progress | Choose a name in **Active save**. Check the last save time before playing. |
| Keep a portable backup | After the game saves, choose **Back up to ZIP** and pick a new file outside the installation. Keep backups private. |
| Restore | Enter an unused name, then choose **Restore from ZIP**. Skip Create. The old slot stays intact. |
| Recover a previous session | Use **Open saves folder**. Restore `<slot>\previous.zip` to a new name before playing again. |

Use up to 30 letters A–Z, digits, spaces, hyphens or underscores. Begin with a letter or digit. The game controls when progress is saved. Wait for the save indicator to finish before exiting.

- `saves\active.txt` selects the slot. Its default is `Main`. The record lives under `saves\<slot>\dev_hdd0\home\00000001\savedata\<TITLE_ID>-AUTO-\GOMI-REC`.
- With valid progress, Play replaces `previous.zip` with a snapshot **before** starting the game. Keep separate backups for milestones.
- The base decides the directory ID. After a base rebuild, Play backs up the selected slot and moves its autosave to the new ID inside that slot. Other slots wait until selected. Short cross-region reads succeeded. Back up first because late-game flags and unlocks are unverified.
- ZIP backups contain the autosave files only. Settings and local trophy data are separate. Copy all of `saves\` with the game closed to preserve all slots and local metadata.
- **Regional export** writes a raw `<TITLE_ID>-AUTO-\GOMI-REC` for the chosen region in a new folder. Only the directory name changes. The PC compatibility layer uses a file list for `PARAM.PFD`. A PS3 needs valid console metadata and authentication. **Direct PS3 import is unavailable.** Keep original console saves separate. See [Sony’s saved data utility](https://manuals.playstation.net/document/en/ps3/current/game/copysavedata.html).

## Updating

1. Close the game and launcher. Back up `saves\` and `.local\launcher.ini` if present. For earlier versions, also copy `.local\<TITLE_ID>\run\gamedata` somewhere safe.
2. Extract the complete new Windows kit over the old kit. Keep the private `original\` folder. Start **TrashCanLauncher.exe**. Version 0.5 used `TrashCan.exe` at the top level. That old launcher may remain there after extraction.
3. Choose your existing base and **Build**. If needed, point Setup at the original files. The rebuilt game is `build-probe\TrashCan.exe`. Always play through the new launcher.
4. Select **Main** on first launch. The launcher copies an existing matching autosave from the old game directory when first preparing Main. The old save remains in place. Check progress and make a ZIP backup **before** changing base.

**Rollback.** Extract the previous [Windows release](https://github.com/elliottn73/TrashCan/releases) into an empty directory and rebuild with a copy it supports. Version [0.5.0](https://github.com/elliottn73/TrashCan/releases/tag/v0.5.0) supports US only and predates named slots. Use its original backup. Older versions may not understand newer data.

## Troubleshooting

- **Build is grey.** Pick one complete base. Add missing readable files shown in `.local\setup.log`. Clear selection safely resets the launcher selection.
- **Setup or Play fails.** Re-extract the complete verified ZIP into a short writable path. Keep `tools\`. To repair or change base, run `.\TrashCanLauncher.exe --repair` in PowerShell from that folder. Setup cannot download missing tools.
- **A slot appears empty.** Check the selected name and title ID, then restore a backup into a new slot. Never replace a save with the game's blank `__RAW__` template. For a damaged active name, close the launcher, back up `saves\` and move `active.txt` out of that folder to return to Main.
- **A scene stutters.** Try 60 FPS, Original UI and AA off, then revisit the scene after a restart. First-use pipeline compilation and asset preparation can affect timing.
- **Missing characters.** Check your installed regional data and Windows language fonts. Some translations are partial. [Known issues and reporting](TESTING.md).
