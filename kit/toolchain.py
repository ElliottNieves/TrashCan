"""Verify and unpack the offline Windows build kit."""
from pathlib import Path
import concurrent.futures
import hashlib
import json
import os
import shutil
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / ".tools"
CACHE = ROOT / ".cache"
LOCK = Path(__file__).with_name("dependencies.json")
BUNDLED = Path(__file__).with_name("portable.json")


def sha(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def write(root, key, stream):
    path = root / key
    if not path.resolve().is_relative_to(root.resolve()):
        raise ValueError("Archive entry outside tool directory")
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as output:
        shutil.copyfileobj(stream, output, 1024*1024)


def extract(path):
    name = path.name
    print("Preparing " + name, flush=True)
    with zipfile.ZipFile(path) as z:
        for item in z.infolist():
            if item.is_dir():
                continue
            key = item.filename
            if name == "llvm-mingw-x64.zip":
                root = TOOLS/"mingw"
            elif name == "ps3recomp.zip":
                root = ROOT/"ps3recomp"
                key = key.partition("/")[2]
                if not key or key.startswith((".git/",".github/")):
                    continue
            elif name.endswith(".whl"):
                root = TOOLS/"deps"
                if name in ("cmake.whl","ninja.whl"):
                    if key.endswith("/bin/ninja.exe") or key.endswith("/scripts/ninja.exe"):
                        key = "bin/ninja.exe"
                    elif key.endswith(("/cmake.exe","/cmcldeps.exe")):
                        pass
                    elif not key.startswith("cmake/data/share/"):
                        continue
            elif name == "libdeflate.zip":
                if key not in ("libdeflate.dll","COPYING.txt"):
                    continue
                root = ROOT/"build-probe"
                if key=="COPYING.txt":
                    key="libdeflate-LICENSE.txt"
            elif name == "sdl.zip":
                root = TOOLS
            else:
                raise ValueError("Unexpected tool archive "+name)
            with z.open(item) as stream:
                write(root,key,stream)


def archives():
    # A release uses only its tools folder. Developers prepare .cache explicitly.
    folder = ROOT/"tools"
    if not folder.exists() and (ROOT/".git").exists():
        folder = CACHE
    files = []
    for name, digest in json.loads(BUNDLED.read_text(encoding="utf8")).items():
        path = folder/name
        if not path.is_file() or sha(path) != digest:
            hint = ("Run kit/portable.py to prepare the source checkout."
                    if folder == CACHE else "Extract the complete Windows kit again.")
            raise RuntimeError(f"Missing or damaged tool {name}. {hint}")
        files.append(path)
    return files


def prepare():
    stamp = TOOLS/"ready"
    version = sha(BUNDLED) + sha(Path(__file__))
    required = ("build-probe/libdeflate.dll","ps3recomp/tools/ppu_loader.py",
                ".tools/deps/bin/ninja.exe",".tools/deps/cmake/data/bin/cmake.exe",
                ".tools/SDL3-3.4.22/lib/x64/SDL3.dll",
                ".tools/mingw/include/windows.h",".tools/mingw/include/c++/v1/vector",
                ".tools/mingw/x86_64-w64-mingw32/lib/libd3d12.a")
    tools = ("clang.exe","clang++.exe","clang-22.exe","ld.lld.exe","llvm-ar.exe",
             "llvm-ranlib.exe","windres.exe","libLLVM-22.dll","libclang-cpp.dll",
             "libc++.dll","libunwind.dll")
    if (not stamp.is_file() or stamp.read_text(encoding="utf8") != version or
            not all((ROOT/p).is_file() for p in required) or
            not all((TOOLS/"mingw/bin"/p).is_file() for p in tools)):
        print("Checking bundled build tools",flush=True)
        sources = archives()
        stamp.unlink(missing_ok=True)
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            list(pool.map(extract,sources))
        stamp.write_text(version,encoding="utf8")

    # Isolate the build from an installed compiler, SDK or developer prompt.
    system = Path(os.environ["SystemRoot"])/"System32"
    bins = [TOOLS/"python",TOOLS/"mingw/bin",TOOLS/"deps/cmake/data/bin",TOOLS/"deps/bin"]
    os.environ["PATH"] = os.pathsep.join(map(str,bins+[system,system.parent,system/"WindowsPowerShell/v1.0"]))
    for key in ("INCLUDE","LIB","LIBPATH","VCINSTALLDIR","VSINSTALLDIR","WindowsSdkDir",
                "CFLAGS","CXXFLAGS","LDFLAGS","CMAKE_TOOLCHAIN_FILE","CMAKE_PREFIX_PATH",
                "CPATH","C_INCLUDE_PATH","CPLUS_INCLUDE_PATH","LIBRARY_PATH","COMPILER_PATH",
                "CL","_CL_","LINK","_LINK_","RC","AR","CC","CXX"):
        os.environ.pop(key,None)
    os.environ["PYTHONUTF8"] = "1"
    for exe in ("clang.exe","clang++.exe","cmake.exe","ninja.exe","ld.lld.exe","windres.exe","python.exe"):
        loc = shutil.which(exe)
        if not loc or Path(loc).resolve().parent not in [p.resolve() for p in bins]:
            raise RuntimeError("Missing local build tool " + exe)


if __name__ == "__main__":
    prepare()
