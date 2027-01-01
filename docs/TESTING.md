# Test record and known issues

[Report a bug](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml) · [Setup and recovery](SETUP.md) · [Releases](https://github.com/elliottn73/TrashCan/releases)

A **lookup** checks data or import names. A **launch** confirms a screen or a save operation. **Gameplay** covers only the route and interval listed. No full playthrough or independent certification is documented here.

## 0.6.3 checks

These checks used the individual builds listed below while working on 0.6.3. See the [release notes](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3) for checks on the downloadable ZIP.

| Build and route | What happened |
| --- | --- |
| `8b6dfbf` · US menu, Stage 1, three scripted spills and Game Over | With four physical cores the three steady sections each averaged 60 FPS. The 99th percentile frame times were 16.86, 16.93 and 16.77 ms respectively. Including transitions, game updates 30–1194 averaged 59.53 FPS. Five intervals took at least 25 ms. The longest was 167 ms while loading Stage 1. No shader compilation appeared after startup in this run. |
| `8b6dfbf` · US menu, 120 FPS selected | With the existing driver limit, the menu averaged 117 FPS. The 99th percentile was 8.80 ms across game updates 48–231. |
| `075733b` · Japanese install, same-base update | The launcher rebuilt from its own copy and passed `--check`. It preserved the settings file, selected save slot and a marker in that slot. This checks files and launcher behaviour. It doesn’t verify play progression or a cloud restore. |
| `af131a1` · US Stage 4, repeated airships | The four-core test averaged 59.72 FPS with AVX2 and 59.13 with SSE4.1. The 99th percentile was 17.53 ms and 21.36 ms respectively. No intervals reached 25 ms on AVX2. Nine did on SSE4.1. The busiest part still dipped to an average of 58.31 FPS on SSE4.1. |
| `51ecc72` · Japanese Stage 1, AVX2 | The first playable section had no shader or pipeline compiles. The longest interval over game updates 830–879 was 16.93 ms. Loading the level still took 150 ms for one frame. |
| `c0936f5` · Japanese menu, AVX2 | The game prepared five more menu images in advance. The 99th percentile across game updates 312–514 fell from 32.74 ms to 17.10 ms. Two intervals still took over 25 ms. The longest took 57.53 ms while waiting for the next graphics commands. |
| `8107992` · Japanese menu repeat, AVX2 | Updates 44–279 averaged 59.87 FPS. In the shorter menu transition at 312–409 there were three intervals of at least 25 ms. The longest two took about 50 and 47 ms. Neither coincided with shader compilation. |
| `6a92345` · US menu, Stage 1 and Game Over, empty shader cache | The game compiled 117 shaders at startup and none during the run. The Game Over section at 1030–1194 averaged 60 FPS with a 99th percentile of 17.06 ms. Across updates 30–1194, including loading, the average was 59.27 FPS. Six intervals took at least 25 ms. The two longest were 183 ms at the title and 167 ms loading Stage 1. |
| `8107992` · Japanese install, repeat update | Setup rebuilt from the retained files in 28 seconds. `--check` passed and the settings and save files matched their previous contents. |
| `f09cda6` · US title screen, warm shaders | The game used all 78 graphics resources prepared at startup. The longest title interval was still 133 ms. In an earlier comparison, processing the first scene’s graphics commands took 46 ms with preparation and 97 ms without. The wait for the game to send those commands varied between runs. |
| `7d2f625` · In-game report window, Japanese title screen | A short interactive launch used the full CPU, AVX2, 1280 × 720, 60 FPS, Enhanced artwork, no AA, no cheats and an isolated save. Keyboard navigation opened the report from Settings. The preview showed frame 127 at 60 FPS and a previous 150 ms gap at frame 14, matching the session log. Closing the report returned to the game. No report was submitted. |
| `51ecc72` · shader setup, all four bases | Setup compiled 117 shaders each for North America and Europe and 116 each for Japan and Asia. Every file matched a runtime compilation from a US or Japanese launch with an empty shader cache. Europe and Asia share programs with those copies. They still need independent cold launches. |
| Audio · all four indexes, short US gameplay | Both volume groups were recognised in a muted run. Sample tests covered both mixer layouts. Listening and checking levels in every stage remain open. |

These short runs used Windows 11, an i9-12900KF and an RTX 5090. Unless specified, the game used four physical performance cores with one thread each, 3840 × 2160 with 4× MSAA, Enhanced artwork, soft shadows, VRR requested and SSE4.1. Sound was muted and vibration was off. Frame times measure intervals between successful Present calls.

The airship test used an isolated save and a scripted queue of 20 airships. The sample covers game updates 835–1529, with 18 selections reached. The last 320 updates are the busiest section. This is a stress test. A full playthrough, older hardware and the reported Ryzen 7 5800X slowdown still need checking.

### Reporting from the game

**Want to send a bug report from 0.6.3?** Close the game and launcher. Extract the [reporting patch](https://github.com/elliottn73/TrashCan/releases/download/v0.6.3/TrashCan-0.6.3-Cloudflare-reporting.zip) into the folder that contains `TrashCanLauncher.exe` and replace `kit\report_issue.py` when Windows asks. Do this after extracting the main ZIP, including on a fresh install. No rebuild required. The game works without the patch. [Patch checksum](https://github.com/elliottn73/TrashCan/releases/download/v0.6.3/TrashCan-0.6.3-Cloudflare-reporting.zip.sha256) · [Source](https://github.com/elliottn73/TrashCan/blob/6e67500c885d03ac5bf82e213f4d414e4151381f/kit/report_issue.py)

Check the [release notes](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3) for service availability. Sending requires an internet connection. The game never sends reports automatically. If the collector can’t reach GitHub for an extended period, the service stops accepting reports.

Open **Settings** and select **Report a bug or performance issue**. Pick **Performance** or **Bug**. A note is optional. For a glitch, a few words about the item, effect or menu can help us reproduce it. Check the diagnostics and choose **Send report** or **Cancel**.

**Reports are public.** The game sends only the displayed diagnostics and your note to the reporting service. You don’t need a GitHub account. Leave out personal details. The report doesn’t include raw logs, save files, screenshots, computer names, account names or folder paths. The GPU field is the primary Windows display adapter and may differ from the one doing the rendering.

The service limits submissions, groups identical reports and queues them for GitHub. The patch sends reports straight to Cloudflare. The original 0.6.3 reporting address has been retired. Cloudflare receives the connection address. The queue uses a daily hash of the address to limit spam. It doesn’t put the address or hash in the issue. A receipt means the service accepted the report. Once the workflow has run, search [the issue tracker](https://github.com/elliottn73/TrashCan/issues) for the receipt code. If the service is offline, you can still [file a report yourself](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml).

## 0.6.2 checks

Short US development runs used an i9-12900KF and RTX 5090 at 3840 × 2160 with a 60 FPS target, enhanced artwork, soft shadows and 4× MSAA. Each run used a separate save, muted audio and no vibration. The test triggered three spills through the game’s drop handler to reach Game Over. The timings measure the application’s Present calls. They don’t establish how many unique images a monitor displayed.

| CPU configuration | Main menu | Stage 1 | Game Over | Game Over 99th percentile |
| --- | ---: | ---: | ---: | ---: |
| Eight physical cores, AVX2 + FMA | 60.00 FPS | 59.99 FPS | 60.00 FPS | 16.91 ms |
| Four physical cores, one thread per core, SSE4.1 | 60.00 FPS | 59.55 FPS | 60.00 FPS | 16.88 ms |

These are steady sections of two warm-cache runs. On eight cores the route averaged 59.37 FPS including transitions. Six of 2,321 intervals reached 25 ms. The longest was about 167 ms while loading Stage 1. The trace showed no shader compilation after startup on that route. Other stages and first runs can still hitch.

The eight-core run used [3c12e2a](https://github.com/elliottn73/TrashCan/commit/3c12e2a6b82b3bf6fd3a5f163d70662de364420c), and the four-core run used [16c7ae2](https://github.com/elliottn73/TrashCan/commit/16c7ae214c1ad5dd3341a90451d2b6e12ff6654d). The last two CPU changes were checked separately. These results don’t verify performance on older processors or reproduce the reported Ryzen 7 5800X slowdown. The [frame report tool](../kit/frame_report.py) can summarise a diagnostic trace locally.

## 0.6.1 checks

See the [release notes](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.1) for checks on the published ZIP. The display tests cover 56 output choices and the 16:9 fit. A physical ultrawide or 4:3 monitor has yet to be checked.

### Four-thread comparison

A US development build at `09bfe39` ran on four physical cores with one thread per core, selected before launch on a Core i9-12900KF with a GeForce RTX 5090. The test used 3840 × 2160, a 60 FPS target, original art, scripted input, muted output, no vibration, no cheats and no anti-aliasing.

The 50 opening game ticks from 40 to 90 should take 1.67 seconds. The earlier build took 7.83 seconds. After the lock change the interval took 2.27 seconds cold and 1.67 seconds on repeat. Stage 1 ticks 1500–1960 averaged 59.94 presentations per second with a 17.51 ms 99th percentile interval. Cold startup still included a 650 ms pause. This short comparison used a modern CPU with restricted affinity. Performance on older CPUs remains unverified.

## Earlier regional checks

The main test configuration used Windows 11 x64, an Intel Core i9-12900KF and a GeForce RTX 5090. Unless specified otherwise, launch and menu checks used Direct3D 12 at 960 × 540 with a 60 FPS target, original artwork, anti-aliasing off, cheats off, muted output, vibration off and scripted controls. Each base started with isolated progress.

The 16-character build identifiers are SHA-256 prefixes of locally compiled executables. Seven-character identifiers refer to source revisions. Non-US launch checks used earlier regional builds that predate the latest cheat changes.

| Base and build | Test and expected behaviour | Observation |
| --- | --- | --- |
| US `NPUA80247` · `de42700bf4d3a356` | Create a first save and reopen it. | A 30-second launch created the save and completed the write. A 15-second relaunch read all 2,448 bytes. |
| Europe/Australia `NPEA00122` · `bce3b5f5427e4c7c` | Create and reopen local progress, then read a restored US slot. | The local save succeeded in a 34-second launch and reopened in an 18-second run. A 15-second check read the US record. A separate preview reached the language picker. |
| Japan `NPJA00042` · `f73d85b678b3f9f4` | Repeat the local and US save checks. | The 34-second launch and 18-second relaunch succeeded. A separate 15-second check read the US record. |
| Asia `NPHA80058` · `854b9a60198c63a3` | Repeat the local and US save checks. | The 34-second launch and 18-second relaunch succeeded. A separate 15-second check read the US record. |
| US `a607ebc` with Japanese assets, French text and restored progress | Start Main and drop an item in Stage 1. Keep US progress while changing presentation. | The 58-second route showed a Japanese title, French prompts, `NIVEAU 1` and French item names. Objects fell and broke. The US record loaded and saved. |
| All four bases | Look up imports and check whether an unresolved call stops startup. | US and Europe/Australia listed 210 imports each. Japan and Asia listed 207 each. All four called unresolved `cellResc` NID `0x1DD3C4CD` once, received an error and continued. The 24 recording, score and trophy names per region establish lookup coverage only. |
| US candidate `dd00caf` in Windows Sandbox | Build offline from a clean extraction and read-only input. Run `--check`. | Setup compiled `TrashCan.exe`. Both commands exited successfully. The report selected US, English, 2160p and Enhanced artwork. This was a setup check without gameplay. |

For a save round trip, the cellSaveData log must show `new=1`, a completed write, `new=0` after reopening and `op=0` reading all 2,448 bytes of `GOMI-REC`. An early three-region test used an incomplete virtual filesystem and produced no saves. The table reports the repeated checks with complete data. Late unlocks, high scores and compatibility with a physical PS3 remain unverified.

## Earlier development comparisons

### Stage 6 timing

At revision `36ebdfe`, instrumented builds entered Stage 6 Eco directly with a scene selector. Every base used its own assets and data. Settings were 3840 × 2160 Direct3D 12, a 60 FPS target, original artwork, ten job lanes, anti-aliasing and cheats off, muted output and vibration off. The goal was two presentations per game tick.

Each interval ran from the first item through tick 1440, about 20–22 seconds including the meteor boss. The table measures application presentations. P99 is the 99th percentile of the time between presentations.

| Base | Presentations | FPS | Game Hz | P99 ms | Max ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| US | 1,212 | 59.993 | 29.996 | 16.881 | 17.275 |
| Europe/Australia | 1,210 | 59.990 | 29.995 | 16.901 | 17.061 |
| Japan | 1,268 | 59.982 | 29.991 | 16.921 | 17.401 |
| Asia | 1,290 | 59.980 | 29.990 | 16.922 | 17.295 |

All 19 recorded spawn calls per run succeeded. No audio underruns appeared in these logs. Some frames exceeded the 16.67 ms budget. The intervals excluded startup and bypassed normal progression. They cannot establish a locked frame rate, smooth motion for every object, audio quality or access to the ending through normal play.

### Targeted checks

- **Water, oil and CPU paths.** Separate diagnostics at `b12085e` found no mismatches in sampled grid and fluid calculations. Fixture checks for Japan and Asia covered 4,352 grid and 73,728 water block cases per SSE4.1 and AVX2 path. Timing runs excluded duplicate reference calculations. Oil appearance, synchronisation boundaries and older CPUs still need coverage.
- **Weak objects.** An assisted US Stage 1 diagnostic at 540p on `2cd6a86` broke 14 eligible items on first contact and left an ineligible eraser intact. This tested the assist only.
- **Dry decomposition and Persistent fire.** The US Stage 3 diagnostic on `a607ebc` forced item selection and ignition. Burning balls had previously lost health. After the fix, 61 samples detected no water, three balls grew without igniting and 17 surrounding objects stayed lit until breaking. A run containing water was excluded. Unassisted fire behaviour needs a separate comparison.
- **Launcher and saves.** Candidate checks exercised 56 resolution choices, regional routing, settings persistence and reopening without pressing Play. Synthetic tests cover older saves, slot isolation, base changes, invalid archives, damaged progress and overwrite refusal. [Run the suite](BUILDING.md#build-the-public-zip).

## Modes and limitations

The [original release description](https://www.gamespress.com/Trash-Panic-35147) provides a feature inventory. The checks below describe the Windows project. Menu checks used the US base and launch settings above.

| Feature | Observed | Unverified or unavailable |
| --- | --- | --- |
| Main | Short Stage 1 gameplay with French UI. Earlier diagnostics reached Stages 5 and 6. | Normal progression through Stage 5 on Sweets, the Stage 6 ending on Main Dish and credits remain unverified. |
| Mission | Mission 01 opened **Ring The Bell 108 Times** and reached **Mission Start** in the stage. | Completion, reward and persistence need testing. |
| Local Vs. | Two bins appeared with 1P and 2P Start prompts. Cancel began the return transition. | Two physical controllers, separate prompts, match completion and results need testing. |
| Language and artwork | On a clean European boot, withholding input until tick 390 exposed the language list with English selected. The mixed US route showed Japanese artwork and French text together. | Korean and Traditional Chinese are partial. Check fallback glyphs, missing translations, prompt cropping and ending artwork for each language. |
| Services | Offline status, local trophy context registration and reload were observed. The US menu reached local statistics. The manual opened to page 1 of 20 and Cancel returned to the menu. | PSN login, online rankings, trophy synchronisation and video upload are unsupported. Local trophy unlocks, errors after choosing online options and returning to play need testing. |
| Audio | Logs confirmed decoder activity and mixer timing with device output muted. | Listening checks for collision crackle, fire loops, transitions and the ending are pending. |
| Display | Windowed Direct3D 12 and timed 4K routes ran on the test configuration. The renderer can add motion between ticks. | High refresh rates, VRR, anti-aliasing, soft shadows and animation overrides are experimental. Shader compilation can hitch on first use. Some objects and fades may still step. |
| Input and cheats | Scripted controls, launcher settings and the assist checks above were exercised. | Physical focus changes, hot plugging, bindings, rumble and combinations of assists need device testing. |
| Platform | Windows 11 x64 with Intel CPU and NVIDIA GPU. | Windows 10, SSE4.1-only hardware, AMD CPUs and GPUs, integrated graphics and other drivers need verification. Linux, macOS, Vulkan and PS3 builds are unsupported. |

## How to repeat a comparison

1. Record the version in `revision.txt`, base title ID, assets, language, Windows version, CPU, GPU, driver and input device. Use a fresh slot for each base. Disable cheats and vibration. Mute timing runs and conduct listening checks separately.
2. Check the first-run screens, including the European language list. Switch focus away and back, then verify one input registers once. Reach the title, let the first save complete and reopen it. Check for an unexpected new-profile prompt. Back up and restore under another slot name.
3. For the mixed route, build from US files, add Japanese and European data, select Japanese assets and French text, then start Main. Check the logo, item descriptions and US progress. Repeat in a separate installation without supplemental packs to test fallback.
4. Enable the detailed counter and record the version and display options alongside a local clip. Drop the opening bulb from the same position at 30 and 60 FPS. Record missed presentations separately from repeated poses. A 30 Hz recording cannot establish unique 60 Hz motion.
5. For an original-rule comparison, use the same region and difficulty on PS3. Check a crowded bin, a bouncing object, an intact spill, a Smash Chain, a protected Mottainai, a timed boss and an oxygen-starved fire. Record input ticks, boundaries, resting rotation, score, break timing and cue order. **A matched console comparison of this set is pending.** See the [physics notes](TECHNICAL.md#preserving-behaviour).
6. Retest fixes on the same route with fresh progress. Report failures, elapsed time and the longest frame alongside averages. Identify any scene selection, forced events and diagnostic overrides.

## Reporting and follow-up

[Open a bug report](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml) with the build, base and presentation choices, hardware, driver, controls and display settings. Include the shortest steps to reproduce, expected result, actual result and frequency. Add only a short redacted excerpt from `setup.log` or the session’s `.err` log. Remove names, personal paths and device identifiers. Never attach full logs, saves, licences, keys, game files, generated source or a built installation.

The repository maintainer handles triage in the issue tracker. Record the affected revision, reproduction, fix and retest result in the issue. Include the tested route and before-and-after observations. For a previous working build, follow the [rollback instructions](SETUP.md#updating).
