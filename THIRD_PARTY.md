# Components and terms

TrashCan is unofficial. Games, system software and other dependencies remain subject to their respective terms. Only continue if you can use the game and development tools under the applicable terms. This project grants no permission to redistribute the game, translated code or system software.

## In the Windows download

- The launcher embeds the unmodified [CPython 3.13.15 Windows embeddable distribution](https://www.python.org/downloads/release/python-31315/). Its licence and third-party notices are in the embedded archive and extracted to `.tools/python/LICENSE.txt` during setup.
- [SMAA](https://github.com/iryoku/smaa/tree/71c806a838bdd7d517df19192a20f0c61b3ca29d) by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez. The shader, lookup tables and [permission notice](src/third_party/smaa/LICENSE.txt) are in `src/third_party/smaa/`. The shader bytecode in `src/smaa_shaders.inc` was built from these inputs and project shader code.

The [portable manifest](kit/portable.json) identifies the following archives in `tools/`. Keep their licences and third-party notices with them.

- [ps3recomp](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89), MIT, copyright 2026 Ned Heller / sp00nznet. The source archive includes its licence.
- The ATRAC3 decoder is an FFmpeg component adapted by PPSSPP and shipped in [ps3recomp's at3_standalone directory](https://github.com/sp00nznet/ps3recomp/tree/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/third_party/at3_standalone). Its sources and COPYING.LGPLv2.1 are included inside `tools/ps3recomp.zip`. This component uses LGPL-2.1-or-later. The local build compiles these sources with your player. See the [decoder readme](https://github.com/sp00nznet/ps3recomp/blob/e85647a33ce5f9391788f0e3f52ab395a7fe6a89/third_party/at3_standalone/README.txt) for its origin and terms.
- Selected unmodified x64 tools, headers, startup objects and libraries from [LLVM-MinGW 20260616](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260616) for the Windows Universal CRT. The [driver wrappers](https://github.com/mstorsjo/llvm-mingw/blob/20260616/LICENSE.txt) use ISC. [LLVM 22.1.8](https://github.com/llvm/llvm-project/releases/tag/llvmorg-22.1.8) components use Apache 2.0 with LLVM exceptions. See `licenses/` in `tools/llvm-mingw-x64.zip` for the wrapper, LLVM, Clang, lld, compiler-rt, libc++, libc++abi and libunwind notices.
- [MinGW-w64](https://github.com/mingw-w64/mingw-w64) headers and libraries in the same archive carry multiple licences. Its original notices are under `x86_64-w64-mingw32/share/mingw32/`. DirectX and DDK headers come in source form. A copy of the LGPL 2.1 is under `licenses/`.
- Original wheels for [CMake](https://cmake.org/), [Ninja](https://ninja-build.org/), [Capstone](https://www.capstone-engine.org/), [Construct](https://pypi.org/project/construct/), [Colorama](https://pypi.org/project/colorama/), [tabulate](https://pypi.org/project/tabulate/) and [tqdm](https://pypi.org/project/tqdm/). The wheels are ZIP archives with their own metadata and notices.
- [SDL 3.4.22](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) and [libdeflate 1.27](https://github.com/ebiggers/libdeflate/releases/tag/v1.27). Their notices are also copied beside the local player.

## Offline setup

The Windows kit uses the included build tools and the Universal CRT provided by Windows 10 and 11. Python uses its own bundled runtime files. The player statically links its C++ runtime. No Microsoft development toolset, Windows SDK, game data, firmware or RPCS3 binaries are included.

[Upstream sources and hashes](kit/dependencies.json) are for release authors. Setup checks the [portable archive hashes](kit/portable.json) locally. The launcher does not fetch dependencies, send game paths or upload verification results.
