# Following a frame through TrashCan

TrashCan uses **static recompilation**. During setup the launcher translates instructions from a verified copy of the game into code that runs on an x64 CPU. The original program still controls the simulation and the order of gameplay events. At runtime, compatibility libraries implement the PS3 interfaces that program calls.

[Build instructions](BUILDING.md) · [Test record and known issues](TESTING.md) · [Upstream credits and licences](../THIRD_PARTY.md)

## Where code comes from

- **The regional game copy** supplies the executable, embedded processor jobs and assets. [The builder](../kit/build.py) runs the ps3recomp loader and import scanner, extracts jobs for the Cell processor’s Synergistic Processing Units (SPUs) and translates the main Power Processing Unit (PPU) program. The generated code and built game stay in the local installation. The translation does not recover the original developers’ source.
- **TrashCan** supplies the launcher, file checks, regional profiles, runtime hooks, presentation changes, artwork processing and tests. ChatGPT Codex wrote the project-specific code under human direction. [Build preparation](../kit/prepare.py) matches `@@LOCAL(...)` references against the translation for the selected base. To fix a hook, change its template or generator and rebuild. Direct edits to generated files disappear on the next build.
- **Upstream projects** supply the translators, runtime, high-level emulation of system services, graphics command processing, audio decoder and device libraries. The [third-party notices](../THIRD_PARTY.md) list revisions, contributors and local changes.

The public tree also contains generated data. SMAA bytecode comes from the licensed anti-aliasing shader and project wrappers. UI edge tables guide how the artwork generator processes contours in matching source textures. Regional profiles hold identifiers, addresses and validation data. The user’s game files are still required.

## Code map and checks

Use the `.settings`, `.err` and `.out` files with the same timestamp from a single session. Settings show what was requested. The log entries below help identify what ran. Some counters require a diagnostic build.

| Area | Implementation | What to check |
| --- | --- | --- |
| Game clock | [Command delivery](../src/delivery.cmake) and [frame pacing](../src/pacer.cpp) separate clock reads from vertical blank events. The original game advances one simulation tick every two refreshes at 60 Hz. [Pose hooks](../src/pose.cmake) can render intermediate views. | Compare the same drop at 30 and 60 FPS. Check `[tp-pose]` and the detailed counter. Individual objects may retain a previous pose even when presentation reaches 60 FPS. |
| Physics and CPU | [Job preparation](../src/prepare_jobs.py) identifies embedded SPU jobs. [CPU dispatch](../src/cpu_dispatch.cpp) selects supported instructions. Changes to the [grid](../src/grid.cmake), [water](../src/water_codegen.py) and [Havok](../src/havok_codegen.py) address repeated calculations, data layout and worker waits. | `[tp-cpu]` reports SSE4.1 or AVX2+FMA and the number of registered images. For a baseline comparison, launch with `TP_FORCE_SSE41=1`. [The launch script](https://github.com/elliottn73/TrashCan/blob/v0.6.2/smoke.ps1) clears `SPU_INTERP_UNLIFTED` during ordinary play. A job missing a translation can fail. |
| Graphics | The game emits RSX commands. The ps3recomp live draw engine dispatches them, translates shaders and draws through Direct3D 12. See [command publication](../src/fifo_publish.cmake), [descriptor reuse](../src/draw_descriptors.cmake), [pose history](../src/pose_history.inc) and [pipeline preparation](../src/pso_warm.py). | Look for `[D3D12] device` and `[rsx] D3D12 backend init OK`. Missing pipelines may compile on demand. Vulkan and OpenGL are unsupported. |
| Audio | The [native decoder](../src/native_atrac.cpp) handles ATRAC3. The [translated mixer](../src/codec_mixer.py) uses the game’s audio program. [Worker waits](../src/voice_wait.cmake) coordinate processing. The ps3recomp cellAudio implementation sends the mix to Windows through WASAPI. | `[native-audio] ATRAC3 mixer active` confirms decoder activity. Check `[cellAudio]` for device errors. Muted runs exercise cue processing and mixing but cannot reveal audible distortion. There is no firmware decoder fallback. |
| Input | [Gamepad support](../src/gamepads.cpp) connects SDL3 devices. [Input mapping](../src/input.inc) sends keyboard and controller state to the game when focused. XInput can be selected directly and is the fallback if SDL initialisation fails. | Check `[input]` for SDL3 or XInput, then check which ports connected. A scripted input sequence cannot validate physical focus changes or vibration. |
| Regional variants | The [base profile](../kit/regions) and [layout resolver](../kit/regions.py) select addresses and signatures for the executable. [Presentation settings](../kit/presentation.py) and [asset overlays](../kit/pack_overlay.py) select compatible content. Incompatible entries retain base data. | Run `--check` and compare `build=`, `assets=` and `language=` in `check.log`. Inspect text on screen as well, including glyphs supplied by the [Windows font path](../src/font.inc). |
| Saves | The [launcher](https://github.com/elliottn73/TrashCan/blob/v0.6.2/launcher/Saves.cs) calls the [save manager](../kit/saves.py) with a named slot. Play sets `PS3_GAMEDATA_ROOT` before starting the game. The cellSaveData service handles requests in that slot. | Look for `[cellSaveData]` directory, file and completion events. Follow the [recovery instructions](SETUP.md#saves-and-backups), then verify actual progress after loading. |
| Optional cheats | The [rule hooks](../src/practice.cmake) and [item hooks](../src/practice_items.cmake) apply only when requested. | Disable all seven cheats for original-rule comparisons. For the dry decomposition regression, enable Dry decomposition and Persistent fire. Ignite an adjacent pile. The ball should grow after settling and stay unlit. |

## Shader preparation

During a build, [shader_bank.py](../kit/shader_bank.py) reads the verified executable and uses the ps3recomp shader translators to prepare local shader source. The development kit also builds a small [compiler helper](../kit/shader_compile.c) with the renderer’s own [compiler settings](../src/shader_registers.inc). It calls the Windows shader compiler while the native game builds. The generated sources and bytecode stay in the installation.

At startup the renderer compares each cached shader with the full source and compiles any missing programs. It then [prepares common graphics pipelines](../src/pso_warm.inc). Drivers can still need time to create a pipeline. Programs or combinations first encountered during play can still cause a hitch.

The session log shows loaded and compiled shader counts under `[tp-prep]`. The `[tp-pso]` line counts ready pipelines, equivalent entries and recipes that are unavailable for the current copy. A regional recipe can be unavailable when the corresponding shader is absent. Use the [frame report](../kit/frame_report.py) on a diagnostic run to check whether a long interval coincided with a compilation event.

## Frame timing and reports in development

The [title target reserve](../src/title_targets.inc) asks the driver for the sizes of common first-scene render targets. It skips advance allocation when the budget is unknown, when the full set would exceed 4 GiB or when less than 2 GiB would remain. The first draw takes ownership only on an exact match. Unused resources are released. Set `TP_NO_TITLE_TARGETS=1` in a diagnostic run to compare on-demand allocation. The [CPU texture cache](../src/texture.inc) recycles copies unused for 120 frames if a new view would exceed 96 MiB. It verifies the new content before upload.

From the installation folder, run `.\.tools\python\python.exe -B kit\frame_report.py --play-log` for a local summary of the newest session. It does not send anything. A `[tp-gap]` sample marks a gap of 50 ms to two seconds bordering an animated frame, at most once every five seconds. `[tp-slow]` requires two consecutive one-second windows below 90% of the requested rate, capped at 60 FPS. These samples are rate limited. A quiet log cannot prove smooth gameplay.

Source wait measures time from the previous Present return until the source image was ready, floored at zero. Display work includes the display fence and excludes scheduled sleep. Present measures time in the API call. These are wall-clock measurements. They cannot isolate GPU execution time.

The [report tool](../kit/report_issue.py) matches the running game’s process ID to the session settings locally. It reads only selected counts and timings into the preview. The seven cheat flags follow menu order. Stage zero means no stage was identified. The service has no access to the game folder. Only the GitHub workflow can read the queue. It posts the note and diagnostics as plain text and clears them from the queue on acknowledgement.

## Volume controls in development

Setup [indexes recognised audio packets](../src/audio_groups.py) from the supplied copy. The game applies the music or effects setting to matching audio before mixing. Unrecognised packets keep their original level. Master volume affects the whole mix. With all controls at 100% the game skips the extra scaling. A muted diagnostic can confirm the packet groups used in a scene, but checking the balance still requires listening.

## Checking CPU optimisations

The [physics generator](../src/hk_blocks.py) checks the collision and integration programs separately for each regional layout. Japan and Asia use a different set of registers in one collision loop. The generator checks the original loop and the register mapping against the [reviewed operations](../src/hk_collision_loops.py). Each local build keeps its own original routines for fallback.

To check one path at a time, set `TP_HK_COLLISION=2` for support points and matrix transforms, `TP_HK_PARAMS=2` for job parameters or `TP_HK_BLOCKS=2` for individual arithmetic operations. Check the game log for `[tp-hk-collision]` or `[tp-hk-basic]` and any mismatch. The arithmetic check compares individual instructions. It does not measure the speed of grouped operations. Use `0` to turn off the corresponding optimisation. Remove these variables for normal play.

The [name lookup](../src/hk_name_call.py) keeps the table search on the CPU until a memory hook, special address or comparison needs the full translation. The [halfword loops](../src/ppu_halfword.py) use local vector registers only when the memory helpers and loop match the reviewed version. A change in a fingerprint leaves the affected optimisation out. The [8254 worker](../src/worker_8254.py) groups shifts across four inputs on SSE4.1. The AVX2 path already has variable shifts.

- The [reservation lock](../src/hk_atomic.cmake) guards the same PPU writes, reservation checks and SPU conditional stores as upstream. On MinGW, a busy waiter could occupy the CPU needed by the owner. An exclusive Windows SRW lock lets the scheduler park contenders. To reproduce, constrain the process to four physical cores with one logical processor per core **before** starting the game. Compare opening ticks 40–90 before and after the lock change at `09bfe39`. With a 30 Hz game clock those 50 ticks should take about 1.67 seconds. Use only the CPUs actually available on your machine.
- [Draw keys](../src/draw_keys.inc) compare the incoming hash and the actual shader or render-state bytes. A changed program at the same address misses the cache. The renderer still collects fragment constants every draw. [Pipeline selection](../src/draw_keys.cmake) checks the previous slot against the final key after all pass-specific changes. Set `TP_CHECK_DRAW_KEYS=1` before launching to compare hits with the original hashes and linear search. Look for `[tp-keys]` every 120 frames. A `[tp-draw-fail]` key or slot mismatch disables reuse. Set `TP_LEGACY_DRAW_KEYS=1` for the original path. Remove both variables for timing.
- On a second interactive launch, the launcher reads up to three recent logs for the **base** regional variant. It checks at most the first 16 MiB per log and keeps up to 96 validated recipes. The US bank is `.local/learned-pipelines.bin`. Other bases add `-<TITLE_ID>` before the extension. Changing supplementary artwork or language leaves that choice alone. The optional `.local/play-pipelines.bin` is shared. `TP_LEGACY_PIPELINES=1` bypasses preparation.
- [SPU job setup](../src/fast.cmake) reserves stack space for a full fallback context only when neither the grid nor a job slot supplies storage. For task ordering and decompression completion traces set `TP_TRACE_TASKS=1` before opening the launcher. Ordinary play still records errors.

With a configured source checkout, run `python -B -m unittest discover -s kit -p "test_*.py"`. The draw-key fixture uses the kit compiler. Pipeline history tests use temporary logs and synthetic records.

## Imports and offline boundaries

A NID identifies an imported function. Use the generated `EBOOT.imports.json` and `imports_named.json` files locally to trace a function to the upstream library registration and any project override. Keep the generated address lists private.

The US import table lists `0x1DD3C4CD` under `cellResc`. Its exact function remains unresolved. With `PS3_HLE_UNRESOLVED=fail`, the tested calls returned `CELL_ERROR_ERROR`. All four variants continued through startup. The US route reached Stage 1. Other routes may depend on the missing function.

The network manager reported offline. The trophy service registered a local context and accessed a file in the active save slot. There is no PSN trophy synchronisation. The [recording shim](../src/resc.cpp) answers a memory-size query. Recording and video upload are unsupported. See the [mode checks](TESTING.md#modes-and-limitations) for the actions actually attempted.

## Preserving behaviour

The [developers’ presentation covered by GAME Watch](https://game.watch.impress.co.jp/docs/news/347554.html) describes thicker collision boundaries and limits on rotation after objects settle. Compare bounce, settling and spills at equivalent input ticks before adjusting contact to match the visible geometry. For sound, compare cue timing, order and overlapping voices, then listen for distortion separately. The [Mega-Alpha interview](https://www.gamedeveloper.com/game-platforms/interview-mega-alpha-smashes-the-lid-off-i-trash-panic-i-s-soundtrack) gives background on the soundtrack.

For a proposed fix, document the region, relevant hook, purpose, shortest reproduction and observations before and after the change. Add a synthetic fixture to the [kit tests](../kit/) where possible. Report warm-up, measurement interval, frame-time distribution and any reference calculations enabled during a performance check. Keep game instructions, archives, generated code, saves and private captures out of reports.
