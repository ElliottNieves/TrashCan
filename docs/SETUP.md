# Game files, regions and recovery

[Quick start](../README.md#install) · [Saves and backups](#saves-and-backups) · [Updating](#updating) · [Troubleshooting](#troubleshooting)

## Game files

**Choose one complete, decrypted retail copy as the base game.** Any of the four supported variants can be the base. If setup finds several, choose which one to build. The base supplies the game program and physics workers for the whole installation. Changing the base requires a rebuild. You can add artwork, audio and languages from other variants later without their executables.

| Regional variant | Title ID | Retail 01.00 support |
| --- | --- | --- |
| North America | NPUA80247 | Primary development variant |
| Europe and Australia | NPEA00122 | Native build reached the European language menu |
| Japan | NPJA00042 | Experimental. Japanese text and French controls observed |
| Asia | NPHA80058 | Experimental. English text and German controls observed |

All four bases include the seven practice options and regional CPU optimisations. Short tests on one system cannot establish full physics, audio or performance parity. See the [test matrix](TESTING.md) for the routes checked.

Setup makes private copies and leaves the supplied files untouched. It organises the files like this example for North America. Your input folder can have a different layout.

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

- **Folders and loose files.** Choose a folder containing several variants, a title folder, `USRDIR`, `DATA_PACK` or individual files. Combine selections from different locations. Setup recognises readable `EBOOT.elf` or `EBOOT.BIN`, renamed files, extensionless packs and files with extra suffixes. Leave original SDATs in place.
- **Archives.** Unencrypted ZIPs support Store, Deflate, BZIP2 and LZMA. A ZIP can contain several games or two further levels of ZIPs. TAR, TAR.GZ, TAR.BZ2 and TAR.XZ also work. Extract 7z, RAR and disc images first.
- **Split files.** Keep simple byte splits together in one folder. Setup recognises `.66600`, `.001` and `.part1` numbering and raw byte-split ZIPs. Extract multi-volume archives with separate volume headers first.
- **File matching.** Setup checks size and SHA-256. A file can fill two slots only when both expected values match. A filename alone is insufficient. Modified versions, demos, unreadable data and incomplete variants cannot serve as the base. The setup log lists missing or unrecognised files by their expected names.
- **Storage.** Select the folder containing the game data. Setup excludes entire drives, very large collections, links within folders and unsafe archive paths. Archives and split files may require extra temporary disk space.

Setup can identify a PS3 package by its header. It cannot import encrypted packages or use RAP licences. The kit includes no game data, keys, licences for the game, firmware, generated game source or game executable. Game files and verification results stay on the local computer.

## Regional assets and language

The **Assets** tab lists each installed regional variant and its title ID. **Built from** identifies the base. Settings save immediately and apply at the next launch. The same executable runs with the base game’s rules, item selection, physics and save folder.

- **Game assets** selects the launcher preview, title graphics, compatible object visuals, scenery, ending artwork and matching sounds. North America and Europe share the same game archives. Asia includes Korean and Traditional Chinese logos with matching icons.
- **UI and text language** sets menu labels, HUD, item names, results, mission text and manual pages. North American or European data unlocks all 16 choices. Japanese and Asian data alone offer Japanese, English, Korean and Traditional Chinese. Some translations are partial, especially Korean and Traditional Chinese. The game can still show its own language picker, agreements, system dialogs and network text. The launcher and PC settings are in English.
- **Reset to defaults** restores the base variant’s artwork and default language.

To add another variant, select **Choose folder** or **Choose files** on the **Assets** tab, or drop the files there. Include `PARAM.SFO`, `ICON0.PNG` and readable `DATA_PACK` files. The launcher ignores additional executables at this step. Metadata and icons alone can supply a preview and select an existing title model. A North American or European title on a Japanese or Asian base needs the corresponding western game data.

For example, build from Japan, add European data and select French text. Switching game assets between Japan and Europe keeps French text and Japanese game logic. The launcher prepares a private runtime copy as needed and reuses it on later launches.

## Display

Choose an output resolution in **Display**. The game and menus keep their original 16:9 shape. Wider screens have black bars at the sides. Narrower screens have bars above and below. In fullscreen, use the display’s native resolution when available. A saved resolution still works after updating. The old aspect ratio setting is ignored.

## Local artwork

The launcher builds its left panel from the supplied title meshes and textures, then caches the high-resolution image locally. A variant with only icons and metadata uses its console icon.

**Enhanced** artwork is generated offline from the supplied splash screens, menus, labels, manuals and results. No account or AI credits are required. Setup corrects edges on recognised splash screens and fits lettering and symbols to matching labels. Other revisions and languages use a general upscaling filter. Some lettering uses standard Windows fonts when available. Edges and lettering may differ slightly from the hand-finished previews.

The kit includes processing instructions only. Retail images and generated texture packs stay local. Select **Original** to return to the supplied artwork at any time.

Variants in the same installation share identical textures. The first launch with a different language or asset set can take longer while the launcher prepares missing textures. The losslessly compressed cache grows with the number of distinct textures used.

## Reporting a problem

Open Settings with **F1** or your chosen shortcut and choose **Report a bug or performance issue**. Check the preview and select **Send report**. You can leave the note blank. The report will be public. [What gets sent](TESTING.md#reporting-from-the-game)

## Audio

**Master volume** changes everything you hear. **Music** and **Sound effects** let you turn one down without turning down the other. All three start at 100%. You can adjust them in the launcher or open Settings while playing. The game keeps your changes for next time.

Sound follows **Game assets** when matching data is available. The original scene controls cues, event timing and mixing. A replacement clip must match the stream format and size. Across the four checked releases, all 347 named clips had identical audio wherever they matched. Japanese and Asian title scenes use three additional drum clips. Changing the logo cannot add new scene events.

The kit uses the native ATRAC3 decoder from ps3recomp. The translated game mixer controls voice timing, mixing and effects. Windows audio handles output. Setup and gameplay require no RPCS3 installation, PS3 firmware or additional audio download.

A North American replay checked 5,013 decoder calls. Overlapping PCM windows stayed aligned. Small differences in decoded sample values remain. Other scenes may use additional audio paths.

## Leaving the game

Press F1 by default to open Settings, choose **Quit game** and confirm. You can also use Alt+F4. Choose a different quit shortcut in **Controls** if you’d prefer a single key. That key opens the confirmation prompt. Wait for the game to finish saving before you quit.

## Saves and backups

Close the game and open **Saves** in the launcher. Each slot holds one autosave. Changing artwork or language keeps the active slot.

| Goal | Steps |
| --- | --- |
| Start fresh | Enter a new name and choose **Create**. The new slot becomes active immediately. |
| Switch progress | Choose a name in **Active save**. Check the last save time before playing. |
| Back up a slot | After the game saves, choose **Back up to ZIP**. Pick a new file outside the installation and keep it private. |
| Restore a backup | Enter an unused name and choose **Restore from ZIP**. Skip **Create**. The existing slot stays intact. |
| Recover a previous session | Choose **Open saves folder**. Restore `<slot>\previous.zip` to a new name before playing again. |

Use up to 30 letters A–Z, digits, spaces, hyphens or underscores. Start with a letter or digit. The game decides when to save. Wait for the save indicator to finish before exiting.

- `saves\active.txt` selects the slot. The default is `Main`. The autosave lives at `saves\<slot>\dev_hdd0\home\00000001\savedata\<TITLE_ID>-AUTO-\GOMI-REC`.
- When the slot contains valid progress, **Play** replaces `previous.zip` with a snapshot before starting the game. Save separate backups for milestones.
- The base determines the directory ID. After a base rebuild, **Play** backs up the active slot and moves its autosave to the new ID within that slot. Other slots migrate when selected. Short cross-region reads succeeded. Back up first because late-game flags and unlocks remain unverified.
- ZIP backups include only the autosave files. Settings and local trophy data are separate. With the game closed, copy the entire `saves\` folder to preserve every slot and its local metadata.
- **Regional export** writes a raw `<TITLE_ID>-AUTO-\GOMI-REC` in a new folder for the chosen variant. Only the directory name changes. The PC compatibility layer uses a file list for `PARAM.PFD`. A PS3 needs valid console metadata and authentication. **Direct PS3 import is unavailable.** Keep original console saves separate. See [Sony’s saved data utility](https://manuals.playstation.net/document/en/ps3/current/game/copysavedata.html).

## Updating

1. Close the game and launcher. Back up `saves\` and `.local\launcher.ini` outside the installation. If `.local\<TITLE_ID>\run\gamedata` exists, back it up too.
2. Extract the entire [new Windows kit](https://github.com/elliottn73/TrashCan/releases) over the existing kit. Keep the private `original\` folder. Open **TrashCanLauncher.exe**. An older installation may still have a launcher named `TrashCan.exe` at the top level.
3. Select the existing base and choose **Build**. If prompted, point setup to the original game files. The rebuilt game is `build-probe\TrashCan.exe`. Always start it through the new launcher.
4. When upgrading from an installation without named slots, select **Main** on the first launch. The launcher copies a matching autosave from the old game directory when it first prepares Main. It leaves the old save in place. Check progress and make a ZIP backup before changing the base.

**Rollback.** Extract a previously saved kit into an empty folder and rebuild from a supported game copy. Check that the kit supports the intended region. Restore the backup made with that kit. Older installations may lack named slots or fail to read newer data.

The launcher reuses unchanged files when updating the same base in the same folder. Moving the installation, changing the base or changing compilers can trigger a full rebuild. Keep the `original` folder inside the installation even if you delete the separate copy you imported.

## Troubleshooting

- **Build is grey.** Choose one complete base. Add missing readable files listed in `.local\setup.log`. **Clear selection** resets the launcher selection without changing the source files.
- **Setup or Play fails.** Extract the complete verified ZIP again into a short writable path. Keep `tools\`. To repair the installation or change the base, open PowerShell in that folder and run `.\TrashCanLauncher.exe --repair`. Setup cannot download missing tools.
- **A slot appears empty.** Check the active name and title ID. Restore a backup to a new slot. Never replace progress with the blank `__RAW__` template. If the active name is damaged, close the launcher, back up `saves\` and move `active.txt` out of that folder to return to Main.
- **A scene stutters.** Try 60 FPS, Original UI and AA off. Restart and revisit the scene. First-use pipeline compilation and asset preparation can affect timing.
- **Characters are missing.** Check the installed regional data and Windows language fonts. Some translations are partial. See [known issues and reporting](TESTING.md).
