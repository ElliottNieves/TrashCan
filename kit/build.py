"""Compile from verified local inputs. Run with the kit's own Python."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import argparse
import artwork
from discovery import Collection
import regions
import json
import game_input
import os
import subprocess
import sys
import toolchain
import shader_bank

ROOT = toolchain.ROOT
EXE = ROOT / "build-probe/TrashCan.exe"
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


def base_options(editions):
    def status(item):
        if item.ready:
            return "ready"
        return "elf" if item.missing==["USRDIR/EBOOT.elf"] else "incomplete"
    return "BaseOptions "+" ".join(item.title+"="+status(item) for item in editions)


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
    args=parser.parse_args()
    if args.add_assets and (args.edition or args.elf):
        parser.error("Asset imports do not take a base regional variant or executable.")
    elf=args.elf.resolve() if args.elf else None
    paths=[p.resolve() for p in args.paths]
    if args.file_list:
        paths.extend(Path(p).resolve() for p in args.file_list.read_text(encoding="utf-8-sig").splitlines() if p)
    os.chdir(ROOT)
    print("Checking game files",flush=True)
    if args.add_assets and not (any(EXE.with_name(n).is_file() for n in (EXE.name,"TrashCanGame.exe","TrashCanPlayer.exe"))
                                and (ROOT/".local/installed.txt").is_file()):
        raise ValueError("Build the game before adding regional data.")
    with Collection(assets_only=args.add_assets) as scan:
        editions=scan.scan(paths,elf)
        for item in editions:
            print("Detected "+game_input.region(item.title)+"  /  "+item.title+"  /  v01.00",flush=True)
            supplemental=item.missing==["USRDIR/EBOOT.elf"] and any(other.ready for other in editions)
            status="Regional assets verified." if supplemental else item.problem()
            print("Verified "+str(len(item.files))+" files. "+status,flush=True)
            if item.missing and not supplemental:
                print("Missing or unrecognised files for "+item.title+"\n"+"\n".join(item.missing),flush=True)
            if args.compare:
                print(json.dumps(dict(title=item.title,matched=len(item.files),missing=item.missing,
                                      verified=not item.missing,buildable=item.ready,artwork=item.art)))
        if args.compare:
            return
        checked=[item for item in editions if item.ready]
        available=[item for item in editions if item.art]
        if args.edition:
            checked=[item for item in checked if item.title==args.edition]
            if not checked:
                raise ValueError("The selected regional variant is incomplete. Check the setup log.")
        if (not args.add_assets and not checked) or not available:
            if args.preview:
                print(base_options(editions),flush=True)
            if len(editions)>1 and not args.add_assets:
                if all(item.missing==["USRDIR/EBOOT.elf"] for item in editions):
                    raise ValueError("Add a readable EBOOT.elf for the regional variant you want to build. Other regional variants can supply assets.")
                raise ValueError("No regional variant is complete. Check the setup log and add the missing files for one regional variant.")
            best=min(editions,key=lambda item:len(item.missing))
            hint=" Add another folder or check the setup log." if best.missing else ""
            raise ValueError(best.problem()+hint)
        if not args.inspect and not args.add_assets and len(checked)>1:
            raise ValueError("Choose a base regional variant before building. Use --edition followed by its title ID.")
        if not args.inspect and not args.add_assets:
            # The selected copy is valid. Invalidate the old completion marker
            # before writing any build output so a cancelled upgrade is retried.
            print("Preparing game build",flush=True)
            (ROOT/".local/installed.txt").unlink(missing_ok=True)
        if args.preview or not args.inspect:
            for item in available:
                artwork.preview(scan,item)
        if args.preview:
            for item in checked:
                game_input.import_game(scan,{"ICON0.PNG":item.files["ICON0.PNG"]},ROOT/".local/preview"/item.title)
            print(base_options(editions),flush=True)
        if args.inspect:
            return
        primary=None if args.add_assets else checked[0].title
        for item in available:
            # A complete set of resource archives is also useful without
            # a second executable. It cannot be selected as a build.
            if not item.missing or item.missing==["USRDIR/EBOOT.elf"]:
                # Only the selected base supplies code. Even a complete extra
                # copy contributes data only. Leave existing originals alone.
                files={name:source for name,source in item.files.items()
                       if item.title==primary or name!="USRDIR/EBOOT.elf"}
                game_input.import_game(scan,files,ROOT/"original"/item.title)
            else:
                art={name:source for name,source in item.files.items() if "/" not in name}
                game_input.import_game(scan,art,ROOT/".local/editions"/item.title)
        if args.add_assets:
            return
    local=ROOT/".local"/primary
    local.mkdir(exist_ok=True,parents=True)
    elf_path=ROOT/"original"/primary/"USRDIR/EBOOT.elf"
    if toolchain.sha(elf_path)!=regions.RELEASES[primary]["elf"][1]:
        raise ValueError("Executable changed during setup.")
    toolchain.prepare()
    artwork.interface(primary,primary,artwork.default_language(primary))
    lift(elf_path,local,primary)
    files=shader_bank.seed(ROOT,local,elf_path,regions.RELEASES[primary]["elf"][1])
    from prepare import build
    # The shader worker only consumes in-memory translations. Overlap its
    # single compiler with configuration, then join before marking ready.
    with ThreadPoolExecutor(max_workers=1) as compiler:
        shaders=compiler.submit(shader_bank.compile_missing,ROOT,local,files)
        build(ROOT,local,elf_path,JOBS,run,primary)
        shaders.result()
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
