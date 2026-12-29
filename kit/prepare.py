"""Resolve hooks against locally translated instructions and build one player."""
import hashlib
import re
import subprocess
import regions
import sys
from functools import lru_cache
from pathlib import Path


def materialise(root, local, title=regions.US):
    layout=regions.Layout(title)
    @lru_cache(maxsize=12)
    def unit(number):
        path = local / ("generated/ppu_recomp_" + number + ".cpp")
        return path.read_text(encoding="utf-8").splitlines()

    def anchor(match):
        number,line,length,digest = match.groups()
        if digest in layout.profile.get("anchors",{}):
            number,line,length,digest=layout.profile["anchors"][digest]
        code = unit(number)[int(line)].strip()[:int(length)]
        if hashlib.sha256(code.encode()).hexdigest()[:16]!=digest:
            raise RuntimeError("Unexpected translation in unit "+number+" at line "+line)
        return code

    for item in sorted((root/"src").rglob("*")):
        if not item.is_file():
            continue
        path = root/"probe"/item.relative_to(root/"src")
        if title!=regions.US and item.name in ("hk_name_call.py","hk_name_test.inc"):
            continue
        if layout.profile.get("eastern") and item.name in (
                "hk_name.cmake","hk_blocks.cmake","gate_patch.cmake"):
            continue
        data = layout.apply(item.name,item.read_bytes())
        if b"@@LOCAL(" in data:
            data = re.sub(r"@@LOCAL\((\d{3}),(\d+),(\d+),([a-f0-9]{16})\)@@",
                          anchor,data.decode("utf-8")).encode("utf-8")
            if b"@@LOCAL(" in data:
                raise RuntimeError("Incomplete hook template "+item.name)
        if not path.is_file() or data!=path.read_bytes():
            path.parent.mkdir(exist_ok=True,parents=True)
            path.write_bytes(data)


def build(root,local,elf,jobs,run,title=regions.US,alternate=False):
    print("Matching local code and preparing physics workers",flush=True)
    materialise(root,local,title)
    output = root/"build-probe"
    output.mkdir(exist_ok=True)
    # Use the same compiler work tree, but never relink over the installed
    # player when preparing another edition. Keep the linked players small.
    target = ("players/"+title+"/" if alternate else "")+"TrashCanPlayer.exe"
    stamp = output/"configured.sha256"
    key = hashlib.sha256(str(root).encode()+(root/".tools/ready").read_bytes())
    key.update(title.encode())
    key.update(target.encode())
    for folder in ("kit","src"):
        for item in sorted((root/folder).rglob("*")):
            if item.is_file() and "__pycache__" not in item.parts:
                key.update(item.relative_to(root).as_posix().encode())
                key.update(hashlib.sha256(item.read_bytes()).digest())
    if stamp.is_file() and stamp.read_text()==key.hexdigest() and (output/"build.ninja").exists() and (output/"tp_atrac_ppu.cpp").is_file():
        print("Checking the existing build",flush=True)
        run("cmake","--build","build-probe","--target",target,"-j",jobs)
        return
    inputs=subprocess.check_output([sys.executable,"probe/prepare_jobs.py",str(elf),str(local/"jobs")],text=True).splitlines()
    if len(inputs)!=25:
        raise ValueError("Unexpected SPU job count")
    tools = root/".tools/mingw/bin"
    args=["cmake","--fresh","-S","ps3recomp/templates/project","-B","build-probe","-G","Ninja",
          "-DCMAKE_C_COMPILER="+(tools/"clang.exe").as_posix(),
          "-DCMAKE_CXX_COMPILER="+(tools/"clang++.exe").as_posix(),
          "-DCMAKE_RC_COMPILER="+(tools/"windres.exe").as_posix(),
          "-DCMAKE_C_FLAGS=-fms-extensions -D_WIN32_WINNT=0x0A00","-DCMAKE_CXX_FLAGS=-fms-extensions -D_WIN32_WINNT=0x0A00",
          "-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG","-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG",
          "-DCMAKE_EXE_LINKER_FLAGS=-static","-DFETCHCONTENT_FULLY_DISCONNECTED:BOOL=ON",
          "-DPS3RECOMP_ATRAC_LGPL=ON","-DCMAKE_BUILD_TYPE=Release","-DCMAKE_TRY_COMPILE_CONFIGURATION=Release","-DRECOMP_DIR="+(local/"generated").as_posix(),
          "-DPython3_EXECUTABLE="+Path(sys.executable).as_posix(),"-DPORT_SPU_INPUTS="+";".join([elf.as_posix()]+inputs),
          "-DPORT_EXTENSIONS="+(root/"probe/probe.cmake").as_posix()]
    if regions.PROFILES[title].get("eastern"):
        args.extend(["-DTP_EASTERN_RELEASE=ON","-DTP_GRID_SIMD=OFF"])
    args.append("-DTP_DIRECT_NAME="+("ON" if title==regions.US else "OFF"))
    if alternate:
        args.append("-DTP_PLAYER_DIR="+(output/target).parent.as_posix())
    # A failed reconfiguration must never identify itself as the last build.
    stamp.unlink(missing_ok=True)
    run(*args)
    print("Compiling the Windows player. This can take several minutes.",flush=True)
    run("cmake","--build","build-probe","--target",target,"-j",jobs)
    if not (output/target).is_file():
        raise RuntimeError("Player executable missing")
    stamp.write_text(key.hexdigest())
    print("Build complete",flush=True)
