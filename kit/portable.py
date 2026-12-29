"""Release authoring only. Build a small portable compiler from the pinned archive."""
import json
import os
from pathlib import Path
import subprocess
import zipfile
import toolchain

NOTICES = {
    "llvm": "8d85c1057d742e597985c7d4e6320b015a9139385cff4cbae06ffc0ebe89afee",
    "clang": "ebcd9bbf783a73d05c53ba4d586b8d5813dcdf3bbec50265860ccc885e606f47",
    "lld": "f7891568956e34643eb6a0db1462db30820d40d7266e2a78063f2fe233ece5a0",
    "compiler-rt": "1a8f1058753f1ba890de984e48f0242a3a5c29a6a8f2ed9fd813f36985387e8d",
    "libcxx": "539dd7aed86e8a4f12cbdd0e6c50c189c7d74847e4fecc64ce2c6ee3a01da38b",
    "libcxxabi": "e2b35be49f7284a45b7baca8fc7b3ab7440e7902392b2528a457816b5bb2a15c",
    "libunwind": "b5efebcaca80879234098e52d1725e6d9eb8fb96a19fce625d39184b705f7b6d",
    "llvm-mingw": "8e5db0129069005be2a07be3297e198888fd72fad62a13a611504660c6b7e3c7",
}
ARCHIVE = "llvm-mingw-x64.zip"
BINS = {"bin/"+name for name in (
    "clang.exe", "clang++.exe", "clang-22.exe", "clang-target-wrapper.exe",
    "ld.lld.exe", "llvm-ar.exe", "llvm-ranlib.exe", "llvm-rc.exe", "llvm-cvtres.exe",
    "llvm-windres.exe", "windres.exe", "llvm-dlltool.exe", "llvm-nm.exe",
    "llvm-strip.exe", "ar.exe", "ranlib.exe", "llvm-wrapper.exe",
    "libc++.dll", "libunwind.dll", "libLLVM-22.dll", "libclang-cpp.dll",
    "mingw32-common.cfg", "x86_64-pc-windows-gnu.cfg", "x86_64-w64-windows-gnu.cfg",
)}


# Only the libraries used by the Clang driver and the game. In particular,
# no profiling library, auxiliary GNU tools or binaries for other targets.
LIBS = {"x86_64-w64-mingw32/lib/lib"+name+".a" for name in (
    "c++", "c++abi", "unwind", "mingw32", "moldname", "mingwex", "msvcrt", "ucrt",
    "ucrtbase", "m", "pthread", "winpthread", "advapi32", "shell32", "user32",
    "kernel32", "dbghelp", "gdi32", "winmm", "gdiplus", "d3d12", "dxgi", "dxguid",
    "d3dcompiler", "bcrypt", "synchronization", "ws2_32", "ole32", "winspool",
    "oleaut32", "uuid", "comdlg32",
)}
LIBS.update("x86_64-w64-mingw32/lib/"+n+".o" for n in ("crt2", "crtbegin", "crtend"))


def include(name):
    # Keep the native x64 compilers, their DLLs, headers, static/import
    # libraries and notices. Exclude other targets, debuggers and GNU make.
    return name in BINS or name in LIBS or name in (
        "LICENSE.TXT", "lib/clang/22/lib/windows/libclang_rt.builtins-x86_64.a",
    ) or name.startswith(("include/", "lib/clang/22/include/",
                           "x86_64-w64-mingw32/share/mingw32/"))


def fetch(pair):
    name, spec = pair
    path = toolchain.CACHE / name
    if not path.is_file() or toolchain.sha(path) != spec["sha256"]:
        print("Downloading " + name, flush=True)
        temp = path.with_suffix(path.suffix + ".part")
        result = subprocess.run([str(Path(os.environ["SystemRoot"])/"System32/curl.exe"),
                        "-q", "--proto", "=https", "--proto-redir", "=https",
                        "--retry", "3", "--connect-timeout", "25", "-fsSL",
                        spec["url"], "-o", str(temp)])
        if result.returncode:
            raise RuntimeError("Could not download "+name+". Retry or restore the verified file in .cache.")
        if toolchain.sha(temp) != spec["sha256"]:
            raise RuntimeError("Checksum mismatch for " + name)
        temp.replace(path)
    return path


def add(z, name, data):
    info = zipfile.ZipInfo(name)
    info.create_system = 0
    z.writestr(info,data,compress_type=zipfile.ZIP_DEFLATED,compresslevel=6)


def framework(source, output):
    """Repack only build inputs, notices and credits from the pinned tree."""
    # Includes imports, subprocesses and entry points referenced by upstream CMake.
    tools = {"tools/"+name+".py" for name in (
        "build_spu_workloads", "elf_parser", "extract_spu_images", "find_spu_functions",
        "gen_hle_nids", "gen_imports", "gen_spu_workloads", "nid_database",
        "ppu_disasm", "ppu_lifter", "ppu_loader", "spu_disasm", "spu_elf",
        "spu_lifter", "spu_program_pipeline", "wrap_spu_elf",
    )}
    tools.add("tools/nid_from_protos.json")
    with zipfile.ZipFile(source) as src, zipfile.ZipFile(output,"w") as dst:
        for entry in sorted(src.infolist(),key=lambda e:e.filename):
            path = entry.filename.partition("/")[2]
            if entry.is_dir() or "tests" in path.split("/"):
                continue
            if (path in ("LICENSE","CONTRIBUTORS.md","CITATION.cff","README.md","CMakeLists.txt")
                    or path.startswith(("cmake/","config/","include/","libs/","runtime/",
                                        "templates/project/","third_party/"))
                    or path in tools):
                add(dst,entry.filename,src.read(entry))


def main():
    deps = json.loads(toolchain.LOCK.read_text())
    toolchain.CACHE.mkdir(exist_ok=True)
    expected = json.loads(toolchain.BUNDLED.read_text())
    for name,digest in expected.items():
        if name == ARCHIVE:
            continue
        if name=="ps3recomp.zip":
            source=toolchain.CACHE/name
            if not source.exists() or toolchain.sha(source)!=digest:
                framework(fetch(("ps3recomp-upstream.zip",deps[name])),source)
        else:
            source = fetch((name,deps[name]))
        if toolchain.sha(source) != digest:
            raise ValueError("Unexpected version of "+name)
    if (toolchain.CACHE/ARCHIVE).is_file() and toolchain.sha(toolchain.CACHE/ARCHIVE)==expected[ARCHIVE]:
        return
    full = fetch(("llvm-mingw.zip",deps["llvm-mingw.zip"]))
    output = toolchain.CACHE/ARCHIVE
    with zipfile.ZipFile(output,"w") as z:
        with zipfile.ZipFile(full) as source:
            for item in sorted(source.infolist(), key=lambda item: item.filename):
                name = item.filename.partition("/")[2]
                if not item.is_dir() and include(name):
                    add(z,name,source.read(item))
        if not BINS.issubset(z.namelist()):
            raise ValueError("LLVM layout changed")
        with zipfile.ZipFile(toolchain.CACHE/"ps3recomp.zip") as src:
            lgpl, = (n for n in src.namelist() if n.endswith("/at3_standalone/COPYING.LGPLv2.1"))
            add(z,"licenses/COPYING.LGPLv2.1",src.read(lgpl))
        for part,digest in NOTICES.items():
            url=f"https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-22.1.8/{part}/LICENSE.TXT"
            if part == "llvm-mingw":
                url="https://raw.githubusercontent.com/mstorsjo/llvm-mingw/20260616/LICENSE.txt"
            path = fetch(("license-"+part+".txt",dict(url=url,sha256=digest)))
            add(z,"licenses/"+part+".txt",path.read_bytes())
    digest = toolchain.sha(output)
    print(ARCHIVE,digest,output.stat().st_size)
    if digest != expected[ARCHIVE]:
        raise ValueError("Compiler archive does not match portable.json")


if __name__=="__main__":
    main()
