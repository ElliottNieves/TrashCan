"""Compile from verified local inputs. Run with the kit's own Python."""
from pathlib import Path
import argparse
from contextlib import ExitStack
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
    parser.add_argument("--preview",action="store_true")
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument("--inspect",action="store_true")
    modes.add_argument("--compare",action="store_true")
    modes.add_argument("--add-assets",action="store_true")
    args=parser.parse_args()
    elf=args.elf.resolve() if args.elf else None
    os.chdir(ROOT)
    print("Checking game files",flush=True)
    paths=list(game_input.inputs(args.paths))
    if args.add_assets and not (EXE.is_file() and (ROOT/".local/installed.txt").is_file()):
        raise ValueError("Build the game before adding artwork separately.")
    if elf and len(paths)!=1:
        raise ValueError("A separate executable requires one game folder.")
    with ExitStack() as stack:
        checked={}
        artwork={}
        failures=[]
        for path in paths:
            src=stack.enter_context(game_input.source(path))
            if args.compare:
                print(json.dumps(game_input.check(src,compare=True)))
                continue
            try:
                title,files=game_input.check(src,elf)
            except ValueError as error:
                # Only separately authenticated retail metadata + art are
                # eligible here. Never boot from this source or import its code.
                if elf:
                    raise
                try:
                    title,files=game_input.art_files(src)
                except ValueError:
                    raise error
                artwork_only=True
                failures.append(str(error))
                print("Artwork only for "+title+". "+str(error),flush=True)
            else:
                artwork_only=False
            if title in artwork or title in checked:
                raise ValueError("Choose only one copy of "+title)
            files.update(game_input.extra_icons(src,title))
            (artwork if artwork_only else checked)[title]=(src,files)
        if args.compare:
            return
        if args.preview:
            title=next(iter(checked or artwork))
            src,files=(checked or artwork)[title]
            game_input.import_game(src,{"ICON0.PNG":files["ICON0.PNG"]},ROOT/".local/preview"/title)
            print("Preview "+title+" "+str(len(checked)+len(artwork)),flush=True)
        if not args.add_assets and not checked:
            raise ValueError(failures[0]+" Select a compatible game alongside it to use its artwork.")
        if args.inspect:
            return
        LOCAL.mkdir(parents=True,exist_ok=True)
        for title,(src,files) in checked.items():
            game_input.import_game(src,files,ROOT/"original"/title)
        for title,(src,files) in artwork.items():
            game_input.import_game(src,files,ROOT/".local/editions"/title)
        if args.add_assets:
            return
    primary=next(iter(checked))
    elf_path=ROOT/"original"/primary/"USRDIR/EBOOT.elf"
    toolchain.prepare()
    lift(elf_path)
    from prepare import build
    build(ROOT,LOCAL,elf_path,JOBS,run)
    version=ROOT/".local/build-edition.txt"
    tmp=version.with_suffix(".tmp")
    tmp.write_text(primary,encoding="ascii")
    tmp.replace(version)


if __name__=="__main__":
    try:
        main()
    except Exception as exc:
        print("Setup failed. "+str(exc),flush=True)
        raise
