# Verify a download or build the kit

If you want to play, [start here](../README.md#install). These steps explain what runs and how to check it.

## Check the ZIP

Use the Windows asset and the matching `.zip.sha256` from the [same tag](https://github.com/elliottn73/TrashCan/releases/tag/v0.6.0). Run this in PowerShell from your download folder before extracting.

```powershell
$file = 'TrashCan-0.6.0-win64.zip'
$want = ((Get-Content -LiteralPath "$file.sha256" -Raw).Trim() -split '\s+')[0]
$got = (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash
if ($want -ne $got) { throw 'Digest mismatch. Do not run this download.' }
$got
```

Compare the output with the digest in the release notes. SHA-256 detects a changed file relative to the published value. The maintainer controls both, so this check alone cannot authenticate the source or prove binary equivalence. The launcher is unsigned. No independent build attestation is claimed.

## What setup does

The Windows asset includes `TrashCanLauncher.exe`, `revision.txt`, project code, instructions and pinned tools. Installation needs no internet, sign-in, service or system-wide compiler. Run as a normal user in a writable directory.

| Step | Runs and writes relative to the launcher |
| --- | --- |
| Identify | The WPF launcher extracts embedded CPython to `.tools/python`. `kit/build.py` and `kit/discovery.py` inspect selected files. Archives and split files may need temporary storage. |
| Import | Validated local copies go under `original/<ID>`. The launcher reads the supplied files without modifying them. It keeps selection, preferences and logs in `.local`. |
| Prepare | `kit/toolchain.py` checks the [portable hashes](../kit/portable.json) on extraction. It unpacks the framework, tools and libraries to `ps3recomp`, `.tools` and `build-probe`. Local image processing prepares previews and an artwork cache. |
| Translate | The Python lifters generate private PPU and SPU data under `.local/<ID>`. `kit/prepare.py` creates local hook sources in `probe`. CMake, Ninja and LLVM-MinGW build `build-probe/TrashCan.exe`. |
| Play | The launcher extracts its PowerShell scripts and runs Windows PowerShell in a child process. It prepares regional content, cached pipelines and the selected save, then starts the game. Session logs are in `.local/<ID>/run`. Saves live under `saves`. |
| Remove | Close the app, copy saves and preferences somewhere safe, then remove the extracted folder if you want to uninstall. Keep the separate source game files. |

Nothing from a built installation should be repackaged. The retail program and its translation stay on the user's computer. Old caches, logs, paths, settings and profile data can be personal.

## Build the public ZIP

On a Windows x64 build machine with Git, CPython 3.13, .NET Framework 4.8 and Windows PowerShell, use a clean checkout. No game is required to build the launcher or distribution ZIP.

```powershell
git clone --branch v0.6.0 https://github.com/elliottn73/TrashCan.git
Set-Location TrashCan
git rev-parse HEAD
python -B kit/portable.py
python -B -m unittest discover -s kit -p "test_*.py"
powershell.exe -NoProfile -File .\Build-Kit.ps1 -Package -Version 0.6.0
python -B Verify-Kit.py .\TrashCan-0.6.0-win64.zip 0.6.0
```

Compare the revision with the full commit in the release notes. Respect your machine's script policy. Release authoring fetches missing [pinned inputs](../kit/dependencies.json) to `.cache`. [portable.py](../kit/portable.py) selects the x64 compiler components, collects licence texts and subsets the framework. [Build-Kit.ps1](../Build-Kit.ps1) checks the embedded Python digest and compiles the WPF launcher using the system C# compiler. It embeds the launch scripts, notices, icon and Python runtime. The packager checks tracked paths and tool digests, then writes the versioned ZIP and checksum beside it. The developer downloader stays out of the Windows asset.

For a source comparison, extract the ZIP separately. Compare `src/`, `kit/` (except `portable.py`), Markdown and `docs/` byte for byte with `git archive` at the same revision. Hash each file under `tools/` against `kit/portable.json`. Build the launcher yourself to review code generation and embedded resources. Compiler metadata, input timestamps and ZIP headers can vary. Byte-identical independent builds are unverified.

You can also point the verifier at a downloaded release using the tagged checkout. It never launches the game or launcher. It compares the shipped source and documents with Git, checks the dependency hashes, CRCs and presence of notices, and reports the launcher hash. Compare its output with the release manifest. It cannot establish the provenance of compiled instructions or guarantee legal clearance.

### Smoke checks in a disposable installation

- `TrashCanLauncher.exe --inspect "D:\MyGame"` checks the supplied files. This is a lookup check.
- `TrashCanLauncher.exe --setup "D:\MyGame" --edition NPUA80247` builds the specified base from matching files. Substitute your title ID.
- `TrashCanLauncher.exe --check` writes `.local/check.log` for launch configuration. This does not start gameplay.
- `TrashCanLauncher.exe --test` exercises launcher selections after setup. Use a disposable installation. Check `.local/launcher-test.log` and the process exit code. For GUI commands in PowerShell use `Start-Process -Wait -PassThru` to observe the exit code.

For a clean offline check, disable networking in a new Windows Sandbox or VM, supply a read-only input folder and extract the kit inside the guest. Build from scratch, check for `Build complete`, then run `--check`. Test actual gameplay on hardware with a supported GPU. See [test scope](TESTING.md).
