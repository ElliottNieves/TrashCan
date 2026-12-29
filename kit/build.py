"""Compile from verified local inputs. Run with the kit's own Python."""
from pathlib import Path
import argparse
from discovery import Collection
import regions
import shutil
import json
import game_input
import os
import subprocess
import sys
import toolchain

ROOT = toolchain.ROOT
EXE = ROOT / "build-probe/TrashCanPlayer.exe"
JOBS = str(min(8,max(1,(os.cpu_count() or 2)-1)))


def run(*args):
    subprocess.run(list(map(str,args)),cwd=ROOT,check=True)


def lift(elf_path,LOCAL,title):
    ppu = LOCAL/"ppu"
    src = ROOT/"ps3recomp/tools"
    out = LOCAL/"generated"
    mark=LOCAL/"lift.complete"
    profile=regions.PROFILES[title]
    fingerprint=regions.RELEASES[title]["elf"][1]+":"+profile["code_end"]
    if (mark.exists() and (out/"ppu_recomp_table.cpp").exists() and
            (mark.read_text()==fingerprint or (title==regions.US and mark.stat().st_size==0))):
        return
    print("Translating the game executable locally",flush=True)
    run(sys.executable,src/"ppu_loader.py",elf_path,"-o",ppu)
    run(sys.executable,src/"gen_imports.py",elf_path,"-o",ppu/"imports_named.json")
    run(sys.executable,src/"extract_spu_images.py",elf_path,"-o",LOCAL/"spu")
    run(sys.executable,src/"ppu_lifter.py",elf_path,"--functions",ppu/"EBOOT.functions.json","--hle-stubs",ppu/"EBOOT.imports.json","--code-end",profile["code_end"],"--chunks","48","-j",JOBS,"-o",out)
    mark.write_text(fingerprint,encoding="ascii")


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("paths",type=Path,nargs="+")
    parser.add_argument("--elf",type=Path)
    parser.add_argument("--file-list",type=Path)
    parser.add_argument("--edition",choices=regions.PROFILES)
    parser.add_argument("--preview",action="store_true")
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument("--inspect",action="store_true")
    modes.add_argument("--compare",action="store_true")
    modes.add_argument("--add-assets",action="store_true")
    modes.add_argument("--gameplay",action="store_true")
    args=parser.parse_args()
    if args.gameplay and (not args.edition or args.elf or args.file_list or args.preview or
            len(args.paths)!=1 or args.paths[0].resolve()!=(ROOT/"original"/args.edition).resolve()):
        parser.error("Gameplay requires one installed edition.")
    elf=args.elf.resolve() if args.elf else None
    paths=[p.resolve() for p in args.paths]
    if args.file_list:
        paths.extend(Path(p).resolve() for p in args.file_list.read_text(encoding="utf-8-sig").splitlines() if p)
    os.chdir(ROOT)
    print("Checking game files",flush=True)
    if args.add_assets and not (EXE.is_file() and (ROOT/".local/installed.txt").is_file()):
        raise ValueError("Build the game before adding artwork separately.")
    with Collection() as scan:
        editions=scan.scan(paths,elf)
        for item in editions:
            print("Detected "+game_input.region(item.title)+"  /  "+item.title+"  /  v01.00",flush=True)
            print("Verified "+str(len(item.files))+" files. "+item.problem(),flush=True)
            if item.missing:
                print("Missing or unrecognised files for "+item.title+"\n"+"\n".join(item.missing),flush=True)
            if args.compare:
                print(json.dumps(dict(title=item.title,matched=len(item.files),missing=item.missing,
                                      verified=not item.missing,buildable=item.ready,artwork=item.art)))
        if args.compare:
            return
        checked=[item for item in editions if item.ready]
        checked.sort(key=lambda item: bool(regions.PROFILES[item.title].get("eastern")))
        available=[item for item in editions if item.art]
        if args.edition:
            checked=[item for item in checked if item.title==args.edition]
            if not checked:
                raise ValueError("The selected build edition is incomplete. Check the setup log.")
        if args.preview and available:
            previews=checked or available[:1]
            for item in previews:
                game_input.import_game(scan,{"ICON0.PNG":item.files["ICON0.PNG"]},ROOT/".local/preview"/item.title)
            print("Preview "+previews[0].title+" "+str(len(available)),flush=True)
            if checked:
                print("Buildable "+" ".join(item.title for item in checked),flush=True)
        if (not args.add_assets and not checked) or not available:
            best=min(editions,key=lambda item:len(item.missing))
            hint=" Add another folder or check the setup log." if best.missing else ""
            raise ValueError(best.problem()+hint)
        if args.inspect:
            return
        for item in ([] if args.gameplay else available):
            # A complete set of resource archives is also useful without
            # a second executable. It cannot be selected as a build.
            if not item.missing or item.missing==["USRDIR/EBOOT.elf"]:
                game_input.import_game(scan,item.files,ROOT/"original"/item.title)
            else:
                art={name:source for name,source in item.files.items() if "/" not in name}
                game_input.import_game(scan,art,ROOT/".local/editions"/item.title)
        if args.add_assets:
            return
    primary=checked[0].title
    local=ROOT/".local"/primary
    local.mkdir(exist_ok=True,parents=True)
    elf_path=ROOT/"original"/primary/"USRDIR/EBOOT.elf"
    if toolchain.sha(elf_path)!=regions.RELEASES[primary]["elf"][1]:
        raise ValueError("Executable changed during setup.")
    toolchain.prepare()
    lift(elf_path,local,primary)
    from prepare import build
    if args.gameplay:
        folder=EXE.parent/"players"/primary
        folder.mkdir(parents=True,exist_ok=True)
        stamp=folder/"ready.txt"
        stamp.unlink(missing_ok=True)
        build(ROOT,local,elf_path,JOBS,run,primary,alternate=True)
        shutil.copy2(EXE.parent/"libdeflate.dll",folder/"libdeflate.dll")
        if not all((folder/name).is_file() for name in ("TrashCanPlayer.exe","SDL3.dll","libdeflate.dll")):
            raise ValueError("Incomplete regional player. Build this edition again.")
        revision=(ROOT/"revision.txt").read_text(encoding="ascii").strip()
        tmp=stamp.with_suffix(".tmp")
        tmp.write_text(primary+" "+revision,encoding="ascii")
        tmp.replace(stamp)
        return
    build(ROOT,local,elf_path,JOBS,run,primary)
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
