# Test record and known issues

[Report a bug](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml) · [Setup and recovery](SETUP.md) · [Previous versions](https://github.com/elliottn73/TrashCan/releases)

A **lookup** checks data or imports. A **launch** reaches an observed screen or save operation. **Gameplay** covers only the route and duration stated. No test below represents a full playthrough or independent certification.

## 0.6.0 release checks

The test system ran Windows 11 Pro build 26300, Intel Core i9-12900KF and GeForce RTX 5090. Unless noted, the short launch and menu checks used isolated progress, scripted input, D3D12 at 960×540 with a 60 FPS target, original UI, no AA or cheats, muted device output and no rumble. Builds are identified by the first 16 hex digits of the local executable SHA-256 because a user's compiled executable is private. The non-US checks used earlier regional builds and predate the latest cheat changes.

| Base, title ID and local build | Test and expectation | What happened |
| --- | --- | --- |
| US `NPUA80247` · `de42700bf4d3a356` | Fresh launch, save and reopen | 30 s then 15 s. New directory, complete write, 2,448-byte read on relaunch. |
| Europe/Australia `NPEA00122` · `bce3b5f5427e4c7c` | Same, then read restored US slot | 34 s then 18 s. Local read succeeded, then US record read in 15 s. Earlier preview reached the EU language picker. |
| Japan `NPJA00042` · `f73d85b678b3f9f4` | Same, then read restored US slot | 34 s then 18 s. Local read succeeded, then US record read in 15 s. |
| Asia `NPHA80058` · `854b9a60198c63a3` | Same, then read restored US slot | 34 s then 18 s. Local read succeeded, then US record read in 15 s. |
| US game code `a607ebc` with Japanese assets, French text and restored slot | Title → Main → Stage 1. Expect chosen artwork and language, US save and working drops | Japanese title, French prompts, `NIVEAU 1` and French item names visible. The 58 s run included falling and breaking objects. US record loaded and saved. |
| Four bases, import lookup and first launch | Identify missing functions and see whether boot continues | US/EU had 210 imports each, JP/Asia 207. Each called unresolved `cellResc` NID `0x1DD3C4CD` once, received an error and continued. 24 recording, score and trophy names per region are lookup evidence only. |
| US, `dd00caf` candidate · Windows Sandbox 10.0.26100 | Network off, read-only input, clean unpack, build and `--check`. No gaming GPU or active practice session | Compiled `TrashCan.exe`. Both exit codes were zero. Report selected US, English, 2160p and Enhanced. No gameplay in the sandbox. See the release notes for the final archive check. |

The save evidence is `cellSaveData` reporting `new=1`, a completed write, `new=0` on reopen and `op=0` reading all 2,448 bytes of `GOMI-REC`. An early three-region harness used an incomplete virtual filesystem and produced no saves. Those runs were discarded and repeated with complete data. Reading a record is only a compatibility check. Late unlocks, high scores and physical PS3 compatibility were not validated.

## Earlier development comparisons

**Timed Stage 6 gameplay.** The `36ebdfe` change was checked with private instrumented builds on the test system. A scene selector entered Stage 6 Eco directly. Each base used its own artwork and data, 3840×2160 D3D12, 60 FPS target, original UI, AA off, 10 job lanes, cheats off, mute on and rumble off. The goal was two presentations per game tick. The interval covers the first item through tick 1440, including the meteor boss, about 20–22 seconds per region. The figures below are application presentation timings.

| Base | Presentations | FPS | Game Hz | P99 ms | Max ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| US | 1,212 | 59.993 | 29.996 | 16.881 | 17.275 |
| Europe/Australia | 1,210 | 59.990 | 29.995 | 16.901 | 17.061 |
| Japan | 1,268 | 59.982 | 29.991 | 16.921 | 17.401 |
| Asia | 1,290 | 59.980 | 29.990 | 16.922 | 17.295 |

All 19 recorded spawn calls per run succeeded. No logged audio underruns in these windows. Some frames exceeded the 16.67 ms budget. The test bypassed progression, excluded startup and used a fast PC. It cannot establish a locked frame rate on all hardware or an ending reached through normal play.

- **Water, oil and regional CPU work.** Separate `b12085e` diagnostic runs compared sampled grid and fluid results with reference calculations. No mismatches were observed in the sample. Eastern SSE4.1 and AVX2 paths were also checked with 4,352 grid and 73,728 water block fixture cases per path. Timing excluded duplicate reference calculations. Oil appearance, all synchronization boundaries and real older CPUs need more testing.
- **Weak objects.** An assisted US Stage 1 diagnostic at 540p (`2cd6a86`) broke 14 eligible items on first contact and left an ineligible eraser intact. This only checks the assist.
- **Dry decomposition and Persistent fire.** The US Stage 3 diagnostic (`a607ebc`) used forced item selection and ignition. Before the fix, burning balls lost health. After the fix, 61 sampled checks found no water, three balls grew without igniting, and 17 surrounding objects stayed lit until breaking. A run containing water was excluded. This is separate from checking unassisted fire behaviour.
- **Launcher and saves.** Candidate checks exercised 56 resolution choices, regional routing, profile persistence and reopening without Play. Synthetic save tests cover old saves, slot isolation, changing base, invalid archives, damaged progress and overwrite refusal. [Run the suite](BUILDING.md#build-the-public-zip).

## Modes and limitations

The [original release description](https://www.gamespress.com/Trash-Panic-35147) is a useful feature inventory. Availability in the PS3 release does not imply support here. Menu checks below used the same US game and display settings as the launch checks.

| Feature | Evidence | Remaining work |
| --- | --- | --- |
| Main | Short Stage 1 gameplay with French UI. Stage 5 and 6 reached in earlier diagnostic runs. | Normal progression through Stage 5 on Sweets, Stage 6 ending on Main Dish and credits are unverified. |
| Mission | US menu → Mission 01 → **Ring The Bell 108 Times** instructions → **Mission Start** in the stage. | Completion, reward and persistence pending. |
| Local Vs. | US menu → Vs. → two bins with 1P and 2P Start prompts. Cancel started the return transition. | Two physical controllers, separate prompts, match completion and results pending. |
| Language and artwork | A separate clean EU boot held input until tick 390. The language list appeared with English selected. Japanese title and French labels observed together on the US route. | Verify all fallback glyphs, unavailable translations, cropped prompts and ending artwork per language. Korean and Traditional Chinese are partial. |
| Services | Offline status, local trophy context registration and reload observed. Scrolling the US main menu reached local statistics. The manual opened to page 1 of 20 and Cancel returned to the menu. No score transaction or upload was observed. | No PSN login, network rankings, trophy sync or video upload support. Online selection, error recovery, local trophy unlocks and return to play after each failure are unverified. |
| Audio | Decoder activity and mixer timing observed with output muted. | Listening for crackle under collision load, fire loops, level transitions and the ending is pending. |
| Display | Windowed D3D12 and timed 4K routes on the test system. Renderer can add motion between ticks. | High refresh, VRR, custom ratios, AA, soft shadows and individual animation overrides are experimental. First-use shader compilation may hitch. Some objects and fades can still step. |
| Input and cheats | Scripted input, launcher settings and targeted assist diagnostics. | Physical controller focus, hot plugging, custom bindings, vibration and combinations of all assists need real-device coverage. |
| Platform | Windows 11 x64 on the hardware above. | Windows 10, real SSE4.1-only machines, AMD CPUs/GPUs, integrated GPUs and other drivers need verification. No supported Linux, macOS, Vulkan or PS3 build. |

## How to repeat a comparison

1. Record `revision.txt`, base ID, assets, language, Windows, CPU, GPU, driver and input device. Create a fresh slot for each base. Disable vibration and cheats. Mute output for timing checks. Reserve separate listening checks for sound.
2. Check the first-run screens, including the EU language list. Focus and unfocus the game, try a single input on return and verify it is accepted once. Reach the title, let the save complete and reopen. Confirm no new profile prompt. Back up and restore under a different name.
3. For the mixed route, start with US, add Japanese and European data, select Japanese assets and French text, and start Main. Look for the Japanese logo, French item descriptions and an unchanged US save path. Repeat without the supplemental packs in a separate installation to test fallback.
4. For visual evidence, set the detailed counter in Settings and record the kit version and display options beside your local clip. Drop the opening bulb and compare 30 and 60 FPS at the same position. Record missed frames separately from held animation. A 30 Hz recording cannot establish unique 60 Hz motion.
5. For rule comparisons use the same region and difficulty on PS3. Check a crowded bin, a bouncing item, an intact spill, a Smash Chain, a protected Mottainai, a timed boss and an oxygen-starved fire. Record input tick, boundaries, rotation after settling, score, time to break and cue order. **A matched hardware comparison of this set is pending.** See the [physics notes](TECHNICAL.md#preserving-behaviour).
6. Retest fixes with the same route and a new slot. Include failures, run time and the longest frame alongside averages. Identify diagnostic stage selection or forced events explicitly.

## Reporting and follow-up

[Open a bug report](https://github.com/elliottn73/TrashCan/issues/new?template=bug.yml). Include the shortest reproduction and a few redacted lines from `.local/setup.log` or the latest `.err` in `.local/<ID>/run`. Replace personal paths, names and device identifiers. Never upload full logs, saves, keys, game files, generated source or a built installation.

The repository maintainer is the contact for triage. Track reproduction, affected revision, fix and retest result in the issue. A fix should identify the build, route and before/after observation. If you need to revert, follow [rollback instructions](SETUP.md#updating).
