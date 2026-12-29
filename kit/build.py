"""Compile from verified local inputs. Run with the kit's own Python."""
from pathlib import Path
import argparse
from contextlib import ExitStack
import shutil
import json
import game_input
import os
import subprocess
import sys
import toolchain

ROOT = toolchain.ROOT
LOCAL = ROOT / ".local/NPUA80247"
EXE = ROOT / "build-probe/TrashCanPlayer.exe"
DIGEST = "59863797fa4337715885994836bfe34a2e4b9ec6a171638f68d75b61b842d6f1"
JOBS = str(min(8,max(1,(os.cpu_count() or 2)-1)))


def run(*args):
    subprocess.run(list(map(str,args)),cwd=ROOT,check=True)


def lift(elf_path):
    ppu = LOCAL/"ppu"
    src = ROOT/"ps3recomp/tools"
    out = LOCAL/"generated"
    if (LOCAL/"lift.complete").exists() and (out/"ppu_recomp_table.cpp").exists():
        return
    print("Translating the game executable locally",flush=True)
    run(sys.executable,src/"ppu_loader.py",elf_path,"-o",ppu)
    run(sys.executable,src/"gen_imports.py",elf_path,"-o",ppu/"imports_named.json")
    run(sys.executable,src/"extract_spu_images.py",elf_path,"-o",LOCAL/"spu")
    run(sys.executable,src/"ppu_lifter.py",elf_path,"--functions",ppu/"EBOOT.functions.json","--hle-stubs",ppu/"EBOOT.imports.json","--code-end","0x50b684","--chunks","48","-j",JOBS,"-o",out)
    (LOCAL/"lift.complete").touch()


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("paths",type=Path,nargs="+")
    parser.add_argument("--elf",type=Path)
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument("--inspect",action="store_true")
    modes.add_argument("--compare",action="store_true")
    modes.add_argument("--add-assets",action="store_true")
    args=parser.parse_args()
    elf=args.elf.resolve() if args.elf else None
    os.chdir(ROOT)
    print("Checking game files",flush=True)
    paths=list(game_input.inputs(args.paths))
    if elf and len(paths)!=1:
        raise ValueError("A separate executable requires one game folder.")
    with ExitStack() as stack:
        checked={}
        for path in paths:
            src=stack.enter_context(game_input.source(path))
            if args.compare:
                print(json.dumps(game_input.check(src,compare=True)))
                continue
            title,files=game_input.check(src,elf)
            if title in checked:
                raise ValueError("Choose only one copy of "+title)
            checked[title]=(src,files)
        if args.inspect or args.compare:
            return
        LOCAL.mkdir(parents=True,exist_ok=True)
        artwork=ROOT/".local/artwork"
        artwork.mkdir(exist_ok=True)
        for title,(src,files) in checked.items():
            target=ROOT/"original"/title
            game_input.import_game(src,files,target)
            preview=artwork/(title+".png")
            pending=preview.with_suffix(".tmp")
            shutil.copyfile(target/"USRDIR/DATA_PACK/__RAW__/PIC1.PNG",pending)
            pending.replace(preview)
        if args.add_assets:
            return
    elf_path=ROOT/"original"/next(iter(checked))/"USRDIR/EBOOT.elf"
    toolchain.prepare()
    lift(elf_path)
    from prepare import build
    build(ROOT,LOCAL,elf_path,JOBS,run)


if __name__=="__main__":
    try:
        main()
    except Exception as exc:
        print("Setup failed. "+str(exc),flush=True)
        raise
