# TrashCan

Play **Trash Panic** (ゴミ箱 / Gomibako) on Windows using your own decrypted PS3 copy. TrashCan is an unofficial **static recompilation** project built on [ps3recomp](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89). The launcher builds the game on your PC. The download contains no retail game, translated game code, firmware or keys.

**[Download TrashCan 0.6.0 for Windows x64](https://github.com/elliottn73/TrashCan/releases/download/v0.6.0/TrashCan-0.6.0-win64.zip)** · [SHA-256](https://github.com/elliottn73/TrashCan/releases/download/v0.6.0/TrashCan-0.6.0-win64.zip.sha256) · [Release notes and source](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.0)

> **Preview.** All four retail variants have reached gameplay. Japan and Asia are experimental. Online services are unavailable. [Test results and known issues](docs/TESTING.md)

## Install

1. **Download the win64 ZIP** above. Use **Extract All** to put everything in a writable folder like `C:\Games\TrashCan`. GitHub’s *Source code* archives omit the launcher and tools.
2. **Open `TrashCanLauncher.exe`** and drop in the folder containing your decrypted game. You need a readable game executable and data packs, plus the original `PARAM.SFO` and `ICON0.PNG`. [See the folder layout](docs/SETUP.md#game-files).
3. **Click Build.** If you supplied several complete regional variants, choose a base first. Let the first build finish. This can take several minutes. The launcher copies your files and leaves the originals alone.
4. **Click Play TrashCan.** Open the same launcher next time. Press **F1** in game to adjust settings. Change the shortcut under **Controls**.

One copy is enough. The kit works offline from the first run. No separate SDK, emulator, firmware or AI account is needed. Encrypted PKG, RAP and protected game files cannot be used for setup.

**Already using 0.5.0?** [Back up your save and upgrade](docs/SETUP.md#updating) before rebuilding. The launcher has a new filename.

### What you need

- Windows 10 22H2 or Windows 11 x64, Windows PowerShell and .NET Framework 4.8.
- An x64 CPU with SSSE3 and SSE4.1, and a Direct3D 12 driver with feature level 11_0 or higher. These are technical requirements. [Hardware actually tested](docs/TESTING.md) is narrower.
- About **8 GB free** for one regional variant, including build space. Extra copies, archives and artwork caches can take more.

## What changes on PC?

| Try this | What to expect |
| --- | --- |
| Set 60 FPS and open the detailed counter | Additional poses between the game's 30 Hz simulation steps. Try the same drop at 30 and 60. Higher targets are experimental. |
| Select Original or Enhanced artwork | Compare the title and menu text. The enhanced graphics are generated locally from your copy. |
| Change the controller prompts | Choose PlayStation, Xbox or Nintendo labels. Remapping buttons is a separate setting. Keyboard bindings are available too. |
| Add another region on **Assets** | Mix compatible visuals and sounds with text from your copies. Switching presentation keeps the same game and progress. |
| Create a slot under **Saves** | Start a separate game, back up progress or restore a backup to a new slot. [PC saves and export limits](docs/SETUP.md#saves-and-backups) |
| Try **Cheats** in a spare slot | Practise with optional rule changes such as Unlimited drops. Keep cheats off for comparisons. |

## How it works

Setup translates the game’s PowerPC program and supported SPU workloads into locally compiled x64 code. The original game still schedules gameplay, physics and sound. The project adds Windows-specific code and uses ps3recomp compatibility libraries for console services. Its live RSX command processor translates graphics work to Direct3D 12. Audio uses a native ATRAC3 decoder, the translated mixer and Windows audio. Input uses SDL3, XInput and keyboard support.

This is a static recompilation with compatibility code. It does not recover the original developers’ source. [Follow the code and identify the active paths in your log](docs/TECHNICAL.md).

## Who made this?

I used **ChatGPT Codex for all of the TrashCan-specific programming**. I don’t claim any programming expertise. I chose what to work on, played the builds, compared them with the game I remembered and gave feedback. Codex wrote the code and documentation, investigated problems and ran automated checks. There has been no independent line-by-line audit.

I couldn’t find a recompilation of Trash Panic when I started. It’s a hidden gem worth preserving. I’ve spent weeks lovingly and meticulously tweaking and testing it with Codex, especially how it feels to drop, break and burn a pile of objects. I’m sharing the [results and gaps](docs/TESTING.md) so others can check the work.

The original game is the work of **Japan Studio** and its collaborators, published by **Sony Computer Entertainment**. Thank you to **Ned Heller**, **Caner Saka** and the [ps3recomp contributors](https://github.com/sp00nznet/ps3recomp/blob/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/CONTRIBUTORS.md). See [credits, versions and licences](THIRD_PARTY.md). TrashCan is independent of Sony and the original developers.

## Help and development

- [Setup help, upgrading and recovery](docs/SETUP.md) · [Report a bug](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml) · [Earlier releases](https://github.com/elliottn73/TrashCan/releases)
- [Verify or build the kit](docs/BUILDING.md) · [Runtime and preservation notes](docs/TECHNICAL.md) · [Test matrix](docs/TESTING.md) · [Changelog](CHANGELOG.md)

Keep your game files, saves, generated source, compiled game and full logs private. Share the clean kit link and short redacted diagnostics only.
