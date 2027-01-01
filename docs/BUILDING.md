# Verify a download or build the kit

For installation instructions, see [Install](../README.md#install). This guide explains how to check the Windows download, what the launcher runs and how to build the public kit from source.

## Check the ZIP

Download `TrashCan-0.6.3-win64.zip` and its `.zip.sha256` file from the [same release](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.3). Save both files in one folder. Before extracting the ZIP, open PowerShell there and run the following check.

```powershell
$file = 'TrashCan-0.6.3-win64.zip'
$want = ((Get-Content -LiteralPath "$file.sha256" -Raw).Trim() -split '\s+')[0]
$got = (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash
if ($want -ne $got) { throw 'Digest mismatch. Do not run this download.' }
$got
```

Compare the printed SHA-256 value with the release notes. If the values differ, discard the download. A match confirms that the file agrees with the published checksum. The maintainer publishes both files. The launcher is unsigned, and there is no independent attestation that it was built from the published source.

## What setup does

The Windows ZIP includes `TrashCanLauncher.exe`, `revision.txt`, project source, instructions and pinned tools. Extract it to a writable folder and run the launcher as a regular Windows user. Setup works offline without a sign-in, background service or system-wide compiler.

All paths below are relative to the launcher folder.

| Step | What happens |
| --- | --- |
| Identify | The WPF launcher extracts embedded CPython to `.tools/python`. `kit/build.py` and `kit/discovery.py` inspect the selected files. Archives and split files can require temporary storage. |
| Import | The launcher copies verified game files to `original/<ID>` and leaves the supplied files untouched. It stores selections, preferences and logs in `.local`. |
| Prepare | `kit/toolchain.py` checks the [portable tool hashes](../kit/portable.json) during extraction. It unpacks the framework, tools and libraries into `ps3recomp`, `.tools` and `build-probe`. Local image processing creates previews and an artwork cache. |
| Translate | Python tools translate the game’s PPU and SPU programs into private build inputs under `.local/<ID>`. `kit/prepare.py` creates local hook sources in `probe`. CMake, Ninja and LLVM-MinGW build `build-probe/TrashCan.exe`. |
| Play | The launcher extracts its scripts and starts Windows PowerShell as a child process. It prepares regional content, cached pipelines and the active save before starting the game. Session logs go in `.local/<ID>/run` and saves in `saves`. |
| Optional report | **Send report** sends the preview and optional note over HTTPS to `trashcan-reports.daintyquince2.chatgpt.site`. A GitHub workflow picks up queued reports. Setup and gameplay work offline. [Report details](TESTING.md#reporting-from-the-game) |
| Remove | Close the game and launcher, back up saves and preferences outside the installation, then remove the extracted folder. Keep the original game files separately. |

**Keep built installations private.** They contain retail data, translated game code and a game executable. Logs, caches, settings and save data can contain personal information.

## Build the public ZIP

Use a clean checkout on Windows x64 with Git, CPython 3.13, .NET Framework 4.8 and Windows PowerShell. Building the launcher and distribution ZIP requires no game files. Packaging needs internet access to fetch any missing dependencies.

```powershell
git clone --branch v0.6.3 https://github.com/elliottn73/TrashCan.git
Set-Location TrashCan
git rev-parse HEAD
python -B kit/portable.py
python -B -c "from kit import toolchain as t; t.extract(next(p for p in t.archives() if p.name == 'llvm-mingw-x64.zip'))"
python -B -m unittest discover -s kit -p "test_*.py"
powershell.exe -NoProfile -File .\Build-Kit.ps1 -Package -Version 0.6.3
python -B Verify-Kit.py .\TrashCan-0.6.3-win64.zip 0.6.3
```

Check the full commit ID printed by `git rev-parse HEAD` against the release notes. Follow the local PowerShell execution policy.

1. [portable.py](https://github.com/elliottn73/TrashCan/blob/v0.6.3/kit/portable.py) downloads missing [pinned dependencies](../kit/dependencies.json) to `.cache`, selects the x64 compiler components, collects licences and prepares the required parts of the framework.
2. [Build-Kit.ps1](https://github.com/elliottn73/TrashCan/blob/v0.6.3/Build-Kit.ps1) checks the embedded Python digest and compiles the WPF launcher using the system C# compiler. It embeds the launch scripts, notices, icon and Python runtime. The packager checks tracked files and tool digests before writing the ZIP and checksum. The developer download script stays out of the Windows ZIP.
3. `Verify-Kit.py` compares the packaged source and documentation with Git, checks dependency hashes, ZIP CRCs and required notices, and prints the launcher hash. Compare the results with the release manifest. The same command works on a downloaded ZIP from the matching tag. It runs neither the launcher nor the game.

For an independent source comparison, extract the ZIP separately. Compare `src/`, `kit/` except `portable.py`, Markdown files and `docs/` byte for byte with `git archive` at the same revision. Check each file under `tools/` against `kit/portable.json`. Build the launcher locally to inspect code generation and embedded resources. Compiler metadata, timestamps and ZIP headers can differ. Byte-identical builds remain unverified. The package checks cannot establish the origin of compiled instructions or guarantee legal clearance.

### RecompLauncher integration

The [library manifest](../recomplauncher.json) describes the installer, settings and save locations. The regular launcher still works on its own. To check the integration from PowerShell in a disposable Windows kit, use one complete regional variant.

```powershell
.\TrashCanLauncher.exe --prepare "--game=D:\Games\My decrypted copy"
.\TrashCanLauncher.exe --play
```

`--prepare` accepts one folder or supported archive. Use the graphical launcher to select a base if you have several in the same folder. After updating the kit in place, `--prepare` on its own uses the local copy. To repair missing game files, give it the original folder again. `--play` waits for the game to close so the library can back up the active save.

The local command tests used a stand-in for the game to check that the launcher waits for the final save write. A listing, automated library update and cloud restore through the external app are still unverified.

### Smoke checks in a disposable installation

Use a separate kit folder and a read-only copy of the input files. Substitute the game folder and the title ID of the chosen base in these examples.

| Command | What to check |
| --- | --- |
| `TrashCanLauncher.exe --inspect "D:\MyGame"` | Checks file recognition only. |
| `TrashCanLauncher.exe --setup "D:\MyGame" --edition NPUA80247` | Builds the selected base from matching files. Look for `Build complete`. |
| `TrashCanLauncher.exe --check` | Writes the launch configuration to `.local/check.log` without starting gameplay. |
| `TrashCanLauncher.exe --test` | Exercises launcher selections after setup. Check `.local/launcher-test.log` and the process exit code. |

For GUI commands in PowerShell, use `Start-Process -Wait -PassThru` to inspect the exit code.

For a clean offline check, disable networking in a fresh Windows Sandbox or virtual machine. Supply the read-only input folder, extract the kit inside the guest, build from scratch and run `--check`. Verify gameplay separately on hardware with a supported GPU. See the [test matrix](TESTING.md).
