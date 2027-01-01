# TrashCan

TrashCan is an unofficial **static recompilation** of **Trash Panic** (ゴミ箱 / Gomibako) built on [ps3recomp](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89). The launcher currently builds the game on Windows.

**[Download TrashCan 0.6.3 for Windows x64](https://github.com/elliottn73/TrashCan/releases/download/v0.6.3/TrashCan-0.6.3-win64.zip)** · [SHA-256](https://github.com/elliottn73/TrashCan/releases/download/v0.6.3/TrashCan-0.6.3-win64.zip.sha256) · [Release notes and source](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3)

**Want to send a bug report from 0.6.3?** Close the game and launcher. Extract the [reporting patch](https://github.com/elliottn73/TrashCan/releases/download/v0.6.3/TrashCan-0.6.3-Cloudflare-reporting.zip) into the folder that contains `TrashCanLauncher.exe` and replace `kit\report_issue.py` when Windows asks. Do this after extracting the main ZIP, including on a fresh install. No rebuild required. The game works without the patch.

**TrashCan is still a work in progress.** Performance can be hit or miss depending on your PC. On some systems even opening a menu or getting to the Game Over screen can tank the framerate.

**Already on 0.6.2?** [Back up your saves and follow the update instructions](docs/SETUP.md#updating). You’ll need to rebuild the game with the new launcher. You can use the copy you’ve already imported.

All four retail variants of the game work, but the main build is based on the US/English version (which is almost identical to the Europe / Australia version). One build is made from whichever base game you have, and additional regional variants can be added to provide more language and asset options. The original online services are unavailable. [Test results and known issues](docs/TESTING.md)

## Install

1. **Download the win64 ZIP** above. Use **Extract All** to put everything in a writable folder like `D:\Games\TrashCan`.
2. **Open** `TrashCanLauncher.exe` and target the folder containing your decrypted game. You need a readable game executable and data packs, plus the original `PARAM.SFO` and `ICON0.PNG`. [See the folder layout](docs/SETUP.md#game-files). If your game is encrypted, Google is your friend. You may need a jailbroken PS3 or RPCS3 or a .rap file to get your legally obtained copy ready to build. Encrypted PKG, .rap and protected game files cannot be used for setup.
3. **Click Build.** If you supplied several complete regional variants, choose a base version first. Let the first build finish. This can take several minutes. High resolution UI assets and some textures are generated as part of the build process, but using them is optional. The launcher copies your files into the launcher folder and leaves your originals alone.
4. **Change settings if you want.** Press **F1** in game to adjust settings (hotkey can be changed).
5. **Click Play TrashCan** to launch the game.

### What you need

- Windows 10 or Windows 11 x64, .NET Framework 4.8.
- An x64 CPU with SSSE3 and SSE4.1, and a Direct3D 12 driver with feature level 11\_0 or higher. These are technical requirements. [Hardware actually tested](docs/TESTING.md) is narrower.
- About **8 GB free** storage for one regional variant, including build space. Extra copies, archives and artwork caches will take up more space.

## Features

| Original                                              | TrashCan                                                                                                                                                                          |
| ----------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 30fps cap with dips below 30fps on original hardware. | Additional interpolated poses between the game's 30 Hz simulation steps. Framerate can be set anywhere from 30fps to 1000fps or Unlimited.                                        |
| 540p resolution                                       | Up to 4K resolution                                                                                                                                                               |
| Low res textures.                                     | High res UI and some image textures. Object textures remain original.                                                                                                             |
| Low res PlayStation button prompts                    | Choose PlayStation, Xbox or Nintendo labels. Remapping buttons is a separate setting. Keyboard bindings are available too with UI textures for all keys.                          |
| Regional variant as-is                                | Mix compatible visuals and sounds with text from your copies (i.e. Japanese title screen and visuals with English menu). Switching presentation keeps the same game and progress. |
| No cheats                                             | 7 different cheat modes, toggleable in settings.                                                                                                                                  |

## How it works

Setup translates the game’s PowerPC program and supported SPU workloads into locally compiled x64 code. The original game still schedules gameplay, physics and sound. The project adds Windows-specific code and uses ps3recomp compatibility libraries for console services. Its live RSX command processor translates graphics work to Direct3D 12. Audio uses a native ATRAC3 decoder, the translated mixer and Windows audio. Input uses SDL3, XInput and standard keyboard input.

This is a static recompilation with compatibility code. It does not recover the original developers’ source.

## Who made this?

I'm just a fan of this game. I couldn’t find a recompilation of Trash Panic online, even though it's quite a unique PS3 exclusive, and given the surge of recompilations due to AI, I figured I'd give it a go to see how far I could get. I used **ChatGPT Codex for all of the programming**, and I don’t claim any programming expertise whatsoever. I have spent weeks lovingly and meticulously tweaking and testing it though, which has been fun. I chose what to work on, played the builds, compared them with the original on my actual PS3 and gave feedback. Codex wrote the code and documentation, investigated problems and ran automated checks.

I genuinely think this game is a bit of a hidden gem that's worth preserving. It's got that late 2000s vibe that's quite nostalgic, and comes from a time when people were still really experimenting with physics simulation and gameplay. The graphics, music and gameplay have a very distinct Japanese style, which in combination with the random objects gives a distinct Katamari Damacy similarity.

The original game is the work of **Japan Studio** and its collaborators, published by **Sony Computer Entertainment**. Thank you to **Ned Heller**, **Caner Saka** and the [ps3recomp contributors](https://github.com/sp00nznet/ps3recomp/blob/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/CONTRIBUTORS.md). See [credits, versions and licences](THIRD_PARTY.md). TrashCan is independent of Sony and the original developers.

## Help and development

With the patch installed, open **Settings → Report a bug or performance issue** while playing. A note is optional. Check the diagnostics before clicking **Send report**. When the service is online, reports go to a public GitHub issue without signing in. [Check availability](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3) or use the issue form below. [What gets sent](docs/TESTING.md#reporting-from-the-game)

- [Setup help, upgrading and recovery](docs/SETUP.md) · [Report a bug](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml) · [Releases](https://github.com/elliottn73/TrashCan/releases)
- [Verify or build the kit](docs/BUILDING.md) · [Runtime and preservation notes](docs/TECHNICAL.md) · [Test matrix](docs/TESTING.md) · [Changelog](CHANGELOG.md)

Keep your game files, saves, generated source, compiled game and full logs private. Share the clean kit link and short redacted diagnostics only.
