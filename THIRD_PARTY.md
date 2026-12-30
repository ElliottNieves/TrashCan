# Components and terms

TrashCan is an unofficial static recompilation project. The Windows kit includes the tools and libraries listed below. The original game, its art, music, licensed middleware and translated executable are excluded. Each installation uses a copy supplied by the person building the game.

The project does not grant redistribution rights to the game, translated game code or system software. The terms supplied with each component apply to that component.

## In the Windows download

The [portable manifest](kit/portable.json) records the bundled archives and their checksums. The [dependency list](kit/dependencies.json) identifies the source versions. Keep the original licences and notices with the files.

### Launcher and graphics

- The launcher embeds the unmodified [CPython 3.13.15 Windows embeddable distribution](https://www.python.org/downloads/release/python-31315/). Its licence and third-party notices are in the embedded archive and extracted to `.tools/python/LICENSE.txt` during setup.
- [SMAA](https://github.com/iryoku/smaa/tree/71c806a838bdd7d517df19192a20f0c61b3ca29d) by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez. The shader, lookup tables and [permission notice](src/third_party/smaa/LICENSE.txt) are in `src/third_party/smaa/`. The shader bytecode in `src/smaa_shaders.inc` was built from these inputs and project shader code.

### Recompiler, audio and build tools

- [ps3recomp](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89), MIT, copyright 2026 Ned Heller / sp00nznet. The source archive includes its licence.
- The ATRAC3 decoder is an FFmpeg component adapted by PPSSPP and shipped in [ps3recomp's at3_standalone directory](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/third_party/at3_standalone). Its sources and COPYING.LGPLv2.1 are included inside `tools/ps3recomp.zip`. This component uses LGPL-2.1-or-later. The local build compiles these sources with the game. See the [decoder readme](https://github.com/sp00nznet/ps3recomp/blob/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/third_party/at3_standalone/README.txt) for its origin and terms.
- Selected unmodified x64 tools, headers, startup objects and libraries from [LLVM-MinGW 20260616](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260616) for the Windows Universal CRT. The [driver wrappers](https://github.com/mstorsjo/llvm-mingw/blob/20260616/LICENSE.txt) use ISC. [LLVM 22.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-22.1.8) components use Apache 2.0 with LLVM exceptions. See `licenses/` in `tools/llvm-mingw-x64.zip` for the wrapper, LLVM, Clang, lld, compiler-rt, libc++, libc++abi and libunwind notices.
- [MinGW-w64](https://github.com/mingw-w64/mingw-w64) headers and libraries in the same archive carry multiple licences. Its original notices are under `x86_64-w64-mingw32/share/mingw32/`. DirectX and DDK headers come in source form. A copy of the LGPL 2.1 is under `licenses/`.
- Original wheels for [CMake](https://cmake.org/), [Ninja](https://ninja-build.org/), [Capstone](https://www.capstone-engine.org/), [Construct](https://pypi.org/project/construct/), [Colorama](https://pypi.org/project/colorama/), [tabulate](https://pypi.org/project/tabulate/) and [tqdm](https://pypi.org/project/tqdm/). The wheels are ZIP archives with their own metadata and notices.
- [SDL 3.4.22](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) and [libdeflate 1.27](https://github.com/ebiggers/libdeflate/releases/tag/v1.27). Their notices are also copied beside the game executable.

## Offline setup

The Windows kit uses the included build tools and the Universal CRT provided by Windows 10 and 11. Python uses its own bundled runtime files. The game statically links its C++ runtime. No Microsoft development toolset, Windows SDK, game data, firmware or RPCS3 binaries are included.

[Upstream sources and hashes](kit/dependencies.json) are for release authors. Setup checks the [portable archive hashes](kit/portable.json) locally. The launcher does not fetch dependencies, send game paths or upload verification results.

## Project credits and technical references

- The game, characters, logos, original graphics, physics content and sound belong to their respective rights holders. The [original release information](https://www.gamespress.com/Trash-Panic-35147) credits Japan Studio and Sony Computer Entertainment. No game assets, original middleware binaries or game-derived executable ship in this kit.
- [Ned Heller and the ps3recomp contributors](https://github.com/sp00nznet/ps3recomp/blob/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/CONTRIBUTORS.md) supply the lifters, runtime, system services and graphics foundation. Caner Saka contributed the live RSX draw engine, dispatch and shader work from Yakuza: Dead Souls EX. Credit also goes to sagemono for the earlier draw engine and n0madic for work including SPU image selection, D3D12 vertex program caching and save services. See the included `CONTRIBUTORS.md` for the individual fixes and other authors.
- The pinned framework carries additional source notices, including Sean Barrett and contributors’ stb_image and stb_truetype headers, the envytools-derived RSX tiling work credited to Marcelina Kościelnicka, and the shader authors named above. Keep the in-file notices. The bundled framework is a subset of the pinned upstream tree. `kit/portable.py` selects unchanged files. [Local adaptations](docs/TECHNICAL.md) are separate build steps and overrides.
- [RPCS3 contributors](https://github.com/RPCS3/rpcs3) provided technical references for font layouts (`src/font.inc`), recording memory requests and RSX semaphore initialisation (`src/resc.cpp`). Earlier development used RPCS3 for comparison. The precise historical reference revision was not recorded. The offline kit uses ps3recomp and contains no RPCS3 installation or PS3 firmware.
- The quick-start layout draws on the examples of [Zelda 64: Recompiled](https://github.com/Zelda64Recomp/Zelda64Recomp) and [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp). Neither is a runtime dependency.

### Exact portable wheel versions

| Wheel | Version | Wheel | Version |
| --- | --- | --- | --- |
| CMake | 4.5.1 | Ninja | 1.13.2 |
| Capstone | 5.0.9 | Construct | 2.10.70 |
| Colorama | 0.4.6 | tabulate | 0.10.0 |
| tqdm | 4.70.2 | | |

## Attribution corrections

ChatGPT Codex was used for TrashCan-specific programming, documentation and test automation. The original game and the upstream projects remain the work of their respective creators.

[Report an attribution issue](https://github.com/elliottn73/TrashCan/issues/new) with the relevant file, source revision and credit to correct.
