"""Offline preparation of private launcher portraits and display textures."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

import game_input
import pack_overlay as overlay
import presentation
import regions
import toolchain
import ui_catalog

ROOT=toolchain.ROOT
LOCAL=ROOT/".local"
COMPILER=ROOT/".tools/artwork.exe"
SOURCE=Path(__file__).resolve().parent
# The same packs also contain unused layouts, development pieces and
# alternative logos. Use only each retail model's assembled meshes.
MODELS={
    regions.US:("oubei_title",("ho_logo_mesh","polysurface104")),
    regions.EU:("oubei_title",("ho_logo_mesh","polysurface104")),
    regions.JP:("title_haikei",("pasted__mesh",)),
    regions.ASIA:("title_asiaeigo",("asiaeigo_mesh1",)),
    regions.ASIA+"-ko":("title_hangle",("hgomibako1_mesh1",)),
    regions.ASIA+"-zh-t":("title_hantai",tuple("hainaizi_mesh"+x for x in ("","1","2","3")))
}
PORTRAIT_FILES=tuple("__Comp__/Title_"+name+".sdat" for name in ("Geom","Mat","Tex"))


UI_SOURCES=("artwork.cpp","ui_display.h","ui_metal.h","ui_ranks.h","ui_type.h",
            "ui_fit.h","ui_edges.inc","ui_catalog.py","../src/ui_bc.h")

# The scheduling change produces byte-identical sheets. Keep 0.6.2 packs
# from both the public LF archive and the original mixed-line-ending checkout.
# Match the entire recipe digest so future pixel changes invalidate the cache.
UI_EQUIVALENT={
    "9a1e42895f769de024f1bb7d4e8086bd317edb91c7a514115953020d1a9ce294":
        "3198010ab308238203eb166c724da9355b3b1d99c71ab282ce8d613bf13e4048",
    "722b1ad72e6da3745689a06e3755251c013ee674e4c656d0f6f3e043c6da266f":
        "1b152b7d8fc29aeacd780fecb91a0511c3187072ac2b3875ab49b3aff54867d5",
}


def revision(files=UI_SOURCES+("portrait.h","artwork.py")):
    digest=hashlib.sha256(b"".join((SOURCE/name).read_bytes() for name in files)).hexdigest()
    # Always rebuild the tool itself on a source edit.
    return UI_EQUIVALENT.get(digest,digest) if files==UI_SOURCES else digest


def ensure_compiler():
    version=revision()
    stamp=COMPILER.with_suffix(".version")
    if COMPILER.exists() and stamp.exists() and stamp.read_text()==version:
        return
    toolchain.prepare()
    print("Preparing the local artwork tools",flush=True)
    with tempfile.TemporaryDirectory(dir=COMPILER.parent) as folder:
        tmp=Path(folder)/"artwork.exe"
        subprocess.run(["clang++.exe","-O3","-std=c++17","-static",SOURCE/"artwork.cpp","-lgdiplus","-o",tmp],check=True)
        subprocess.run([tmp,"verify"],check=True)
        tmp.replace(COMPILER)
    stamp.write_text(version,encoding="ascii")


def triangles(data,count,vertices):
    """Decode one title mesh's strip control, sequential indices and eight-lane deltas."""
    explicit,bias,mask_size,width=struct.unpack_from(">HHHB",data)
    if count%3 or width>16 or (vertices+explicit+7)//8!=mask_size:
        raise ValueError("Unexpected title indices.")
    mask=data[8:8+mask_size]
    offset=8+mask_size
    control=data[offset:offset+(count//3+3)//4]
    bits=data[offset+len(control):]
    if len(bits)*8<explicit*width:
        raise ValueError("Truncated title indices.")
    previous=[0]*8
    inserted=sequential=slot=0
    def index():
        nonlocal inserted,sequential,slot
        bit=mask[slot//8]>>(7-slot%8)&1
        slot+=1
        if not bit:
            sequential+=1
            return sequential-1
        pos=inserted*width
        word=int.from_bytes(bits[pos//8:pos//8+3].ljust(3,b"\0"),"big")
        diff=(word>>(24-width-pos%8)) & ((1<<width)-1)
        lane=inserted%8
        previous[lane]+=diff-bias
        inserted+=1
        return previous[lane]
    out=[]
    for i in range(count//3):
        mode=control[i//4]>>(6-2*(i%4))&3
        if mode==3:
            a,b=index(),index()
        elif i==0:
            raise ValueError("Missing first triangle.")
        elif mode==0:
            b=c
        elif mode==1:
            a=c
        else:
            a,b=b,a
        c=index()
        out.extend((a,b,c))
    if inserted!=explicit or sequential!=vertices or min(out)<0 or max(out)>=vertices:
        raise ValueError("Invalid title vertex reference.")
    return out


def batches(data,materials):
    total,start=struct.unpack_from(">II",data)
    for k in range(total):
        base=start+k*128
        slot=data[base+7]
        name=materials[72+132*slot:136+132*slot].split(b"\0")[0].decode("ascii").lower()
        count=struct.unpack_from(">H",data,base+10)[0]
        offset,length,xyz,_,_,_,_,uv,size=struct.unpack_from(">9I",data,base+16)
        n=size//4
        if n<3 or n>4096 or size%4 or count>32768:
            raise ValueError("Unexpected title geometry.")
        ids=triangles(data[offset:offset+(length>>16)],count,n)
        coords=struct.iter_unpack(">fff",data[xyz:xyz+12*n])
        mapping=struct.iter_unpack(">ee",data[uv:uv+4*n])
        points=b"".join(struct.pack("<5f",*pt,*tex) for pt,tex in zip(coords,mapping,strict=True))
        if len(points)!=n*20:
            raise ValueError("Incomplete title geometry.")
        yield name,struct.pack("<I",n)+points+struct.pack("<I",count)+struct.pack("<%dH"%count,*ids)


def scene(packs,choice,path):
    group,parts=MODELS[choice]
    def entries(blob):
        return {n.decode("ascii").lower():overlay.unpack(blob[a:b])
                for g,n,a,b in presentation.records(blob) if g.decode("ascii").lower()==group}
    models,materials,textures=map(entries,packs)
    prefix="hokubei_logo_" if group=="oubei_title" else group+"_"
    layers=[]
    images={}
    for meshes in (("mesh3","mesh"),("mesh1",),parts):
        layer=[]
        for mesh in meshes:
            stem=prefix+mesh
            for name,body in batches(models[stem+".geom.edge"],materials[stem+".mat.edge"]):
                tex=images.setdefault(name,len(images)+1)
                layer.append(struct.pack("<I",tex)+body)
        layers.append(layer)
    with path.open("wb") as output:
        def write_number(v):
            output.write(struct.pack("<I",v))
        write_number(len(images))
        for name in images:
            write_number(len(textures[name]))
            output.write(textures[name])
        points=[]
        for batch in layers[-1]:
            count=struct.unpack_from("<I",batch,4)[0]
            points.extend(struct.iter_unpack("<5f",batch[8:8+20*count]))
        x,y=zip(*[(4000*a/(21.35-c),4000*(2.98-b)/(21.35-c)) for a,b,c,_,_ in points])
        output.write(struct.pack("<ff",-(min(x)+max(x))/2,-(min(y)+max(y))/2))
        for layer in layers:
            write_number(len(layer))
            output.writelines(layer)


def encode_png(rgb):
    """Wrap the native renderer's RGB scanlines in a lossless PNG."""
    w,h=1216,2000
    if len(rgb)!=w*h*3:
        raise ValueError("Incorrect portrait size.")
    def chunk(tag,body):
        return struct.pack(">I",len(body))+tag+body+struct.pack(">I",zlib.crc32(tag+body))
    rows=b"".join(b"\0"+rgb[y:y+w*3] for y in range(0,len(rgb),w*3))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+
            chunk(b"IDAT",zlib.compress(rows,2))+chunk(b"IEND",b""))


def portraits(title,choices,load):
    cache=LOCAL/"portraits"
    cache.mkdir(parents=True,exist_ok=True)
    version=revision()
    needed=[]
    for choice in choices:
        target=cache/(choice+".png")
        mark=target.with_suffix(".version")
        if target.is_file() and mark.is_file() and mark.read_text()==version:
            continue
        shared=next((c for c,model in MODELS.items() if c!=choice and model==MODELS[choice]
                     and all(regions.PACKS[c][k]==regions.PACKS[title][k] for k in PORTRAIT_FILES)),None)
        if shared:
            other=cache/(shared+".png")
            stamp=other.with_suffix(".version")
            if other.is_file() and stamp.is_file() and stamp.read_text()==version:
                with tempfile.TemporaryDirectory(dir=cache) as tmp:
                    copy=Path(tmp)/"shared.png"
                    try:
                        copy.hardlink_to(other)
                    except OSError:
                        shutil.copyfile(other,copy)
                    copy.replace(target)
                mark.write_text(version,encoding="ascii")
                continue
        needed.append(choice)
    if not needed:
        return
    ensure_compiler()
    packs=[load(key) for key in PORTRAIT_FILES]
    for choice in needed:
        if choice.split("-")[0]!=title:
            raise ValueError("Incorrect portrait source.")
        print("Preparing launcher artwork for "+choice,flush=True)
        with tempfile.TemporaryDirectory(dir=cache) as tmp:
            work=Path(tmp)
            scene(packs,choice,work/"scene.dat")
            subprocess.run([COMPILER,"portrait"],cwd=work,check=True)
            target=cache/(choice+".png")
            png=work/"result.png"
            png.write_bytes(encode_png((work/"portrait.rgb").read_bytes()))
            png.replace(target)
            target.with_suffix(".version").write_text(version,encoding="ascii")


def installed_portraits():
    for title in regions.PROFILES:
        folder=ROOT/"original"/title
        choices=[c for c in MODELS if c.split("-")[0]==title and game_input.has_art(ROOT,c)]
        if choices and all((folder/overlay.DATA/k).is_file() for k in PORTRAIT_FILES):
            portraits(title,choices,lambda key:overlay.read_verified(folder,key,regions.PACKS[title]))


def preview(scan,item):
    prefix="USRDIR/DATA_PACK/"
    if not all(prefix+k in item.files for k in PORTRAIT_FILES):
        return
    def load(key):
        source,_=item.files[prefix+key]
        size,digest=regions.PACKS[item.title][key]
        with scan.read(source) as f:
            blob=f.read(size+1)
        if len(blob)!=size or hashlib.sha256(blob).hexdigest()!=digest:
            raise ValueError("Title data changed during setup.")
        return blob
    choices=[c for c in MODELS if c.split("-")[0]==item.title and
             game_input.EDITION_INFO[c].keys()<=item.files.keys()]
    portraits(item.title,choices,load)


def default_language(base):
    return {regions.JP:"ja",regions.EU:"en-gb"}.get(base,"en")


def ui_folders(base,art):
    sources=[base,art.split("-")[0]]
    if base in overlay.EASTERN:
        sources.extend(overlay.WESTERN)
    seen=set()
    for title in dict.fromkeys(sources):
        folder=ROOT/"original"/title
        manifest=regions.PACKS[title]
        if all((folder/overlay.DATA/k).is_file() for k in manifest):
            for k,(_,digest) in manifest.items():
                if k.endswith("_Tex.sdat") and digest not in seen:
                    seen.add(digest)
                    yield folder,k,manifest


def textures(packs,language):
    seen=set()
    for folder,key,profile in packs:
        blob=overlay.read_verified(folder,key,profile)
        for g,n,start,end in presentation.records(blob):
            group=g.decode("ascii","replace")
            name=n.decode("ascii","replace")
            category=ui_catalog.classify(group,name)
            if not category or not ui_catalog.active(group,name,language):
                continue
            dds=overlay.unpack(blob[start:end])
            code=ui_catalog.renderer_key(dds,credits=name.startswith("StaffRoll_"))
            if not code or code in seen:
                continue
            h,w=struct.unpack_from("<II",dds,12)
            if max(w,h)>1024 and not (name.startswith("StaffRoll_") and w==512 and h in (2048,4096)):
                continue
            seen.add(code)
            label=category+"/"+name[:-4]
            _,scale=ui_catalog.recipe(label,w,h)
            yield code,label,w,h,scale,dds


def check_texture(path,w,h):
    try:
        size=path.stat().st_size
        with path.open("rb") as f:
            magic,width,height=struct.unpack("<8sII",f.read(16))
        if (width,height)!=(w,h):
            return False
        return ((magic==b"TPRGBA1\0" and size==16+w*h*4) or
                (magic==b"TPRGBA2\0" and 16<size<16+w*h*4))
    except (FileNotFoundError,struct.error):
        return False


def preload_order(rows, language):
    """Put the images drawn together at menu entry ahead of unused translations.

    The renderer stops preloading at a RAM budget. Never remove a row, change
    its key, or choose a translation here. The game's drawing the original
    texture is still what selects its replacement.
    """
    code, _, manual = presentation.LANGUAGES[language]
    suffix = "_"+code if code else ""
    cards = {"menu/"+name+suffix for name in
             ("ma","mi","vs","st1","st2","st3","st4","st5","accept","cancel",
              "mode_select_tate","page_nextprev","kanban_tex_01")}
    cards.update(("title/press_start"+suffix,"menu/mission_00_babo1","menu/batu_button","menu/maru_button",
                  "menu/info_name","menu/net_ranking","menu/net_ranking"+suffix))
    if language in ("ko","zh-t"):
        cards.add("menu/ma_"+manual)
    # A pack can contain both the original Japanese HUD and a localized
    # set, plus the two-player version. Stage the active single-player set.
    hud = {"hud/"+name+suffix for name in ("next","hold","tmp")}
    common = {"hud/"+name for name in ("outlamp","info","number","head","score_x","line5")}
    common.update("hud/score_%02d"%i for i in range(16))
    pause = {"menu/"+name+suffix for name in
             ("pausetex","pauserelease","retry","returntomenu","giveup","continue")}
    pause.update(("menu/pausemenuicon","menu/pause_tex"))
    # These appear together when the difficulty selector opens. In a
    # multilingual pack, loading the unselected versions first used up
    # the budget before even the pause menu had been read.
    difficulty = {"menu/"+name+suffix for name in
                  ("box_change","mode_select_tateyoko","next","select","hell_babo",
                   "maindish_babo","training_babo","endless_babo",
                   "ssp_bonus00","ssp_bonus01","ssp_bonus02","ssp_bonus03")}
    difficulty.update(("menu/none_babo","menu/sikaku_button","menu/sankaku_button",
                       "menu/info_black","menu/info_gomi3","title/tmsan"))
    active = {"hud/stage%d_start%s"%(i,suffix) for i in range(1,7)}
    active.update(("hud/yajirushi","hud/icon","hud/warning","hud/mottainai"))
    active.update("hud/"+name+suffix for name in
                  ("smash_info","good","great","excellent","boss","boss_info"))
    locales = {"_"+s for s,_,_ in presentation.LANGUAGES.values() if s}

    def priority(row):
        label = row.split("\t",2)[1].lower()
        if label=="results/gameover"+suffix:
            return -1
        if label in ("menu/tuika_tex","results/gameover"):
            return 0
        if label in cards:
            return 1
        if label in hud or label in common:
            return 2
        if label in pause:
            return 3
        if label in ("splash/kidou_logo_00","splash/kiyaku"):
            return 4
        if label in ("menu/slide_haikei","manual/manual_"+manual+"_00"):
            return 5
        if label in difficulty or label in active:
            return 6
        if label in ("splash/kidou_logo_00_en","splash/kidou_logo_01"+suffix,
                     "splash/kidou_logo_02","splash/kidou_logo_03","splash/kidou_tenkan"+suffix):
            return 7
        if label=="results/clearclean"+suffix:
            return 8
        if label[-3:] in locales and label[-3:]!=suffix:
            return 14
        if label.startswith("hud/"):
            return 9
        if label.startswith(("title/","splash/")):
            return 10
        if label.startswith("menu/"):
            return 11
        if label.startswith("results/"):
            return 12
        return 13

    return sorted(rows,key=priority)


def interface(base,art,language):
    """Precompute active UI labels and reuse matching textures across editions."""
    if base not in regions.PROFILES or art not in MODELS or language not in presentation.LANGUAGES:
        raise ValueError("Unknown artwork choice.")
    folder=LOCAL/"ui-enhanced"
    folder.mkdir(parents=True,exist_ok=True)
    packs=list(ui_folders(base,art))
    version=revision(UI_SOURCES)
    signature=version+" "+language+" "+" ".join(d[k][1] for _,k,d in packs)
    stamp=folder/"active.txt"
    ready=folder/"ready.tsv"
    if stamp.is_file() and ready.is_file() and stamp.read_text()==signature:
        if ui_catalog.intact(folder,ready):
            # Upgrade older packs in place without re-decoding the game
            # archives or regenerating any high-resolution textures.
            rows=ready.read_text(encoding="ascii").splitlines()
            ordered=preload_order(rows,language)
            if rows!=ordered:
                with tempfile.TemporaryDirectory(dir=folder) as tmp:
                    new=Path(tmp)/"ready.tsv"
                    new.write_bytes(("\n".join(ordered)+"\n").encode("ascii"))
                    new.replace(ready)
            return
    ensure_compiler()
    prior=folder/"generator.txt"
    saved=prior.read_text().splitlines() if prior.is_file() else []
    known=set(saved[1:]) if saved and saved[0]==version else set()
    print("Preparing Enhanced UI from local game data",flush=True)
    jobs=[]
    rows=[]
    needed=0
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        work=Path(tmp)
        for code,label,w,h,k,dds in textures(packs,language):
            width,height=w*k,h*k
            rows.append(f"{code}\t{label}\t{w}x{h}\t{width}x{height}\n")
            if code in known and check_texture(folder/(code+".tprgba"),width,height):
                continue
            (work/(code+".dds")).write_bytes(dds)
            # The compiler checks its free-space reserve and writes one
            # compressed file at a time, even when several sheets are ready.
            needed=max(needed,16+4*width*height)
            mode,_=ui_catalog.recipe(label,w,h)
            jobs.append((code,f"{mode}\t{k}\t{label}",width,height))
        if not rows:
            raise ValueError("No suitable UI textures found.")
        if shutil.disk_usage(folder).free<needed+(256<<20):
            raise OSError("More space is needed for Enhanced UI. Free up disk space and retry.")
        if jobs:
            print(f"Preparing {len(jobs)} new UI textures",flush=True)
            # Start expensive sheets early. The separate rows list retains
            # the original manifest order for renderer preloading.
            jobs.sort(key=lambda job:job[2]*job[3],reverse=True)
            (work/"jobs.tsv").write_bytes("".join(f"{code}\t{label}\n" for code,label,_,_ in jobs).encode("ascii"))
            subprocess.run([COMPILER,"interface"],cwd=work,check=True)
            for code,_,w,h in jobs:
                if not check_texture(work/(code+".tprgba"),w,h):
                    raise ValueError("Incomplete generated texture.")
        stamp.unlink(missing_ok=True)
        for code,_,_,_ in jobs:
            (work/(code+".tprgba")).replace(folder/(code+".tprgba"))
        manifest=[]
        for row in rows:
            size=(folder/(row[:64]+".tprgba")).stat().st_size
            manifest.append(row.rstrip()+"\t"+str(size)+"\n")
        (work/"ready.tsv").write_bytes("".join(preload_order(manifest,language)).encode("ascii"))
        (work/"ready.tsv").replace(ready)
        known.update(code for code,_,_,_ in jobs)
        (work/"keys").write_text("\n".join([version,*sorted(known)]),encoding="ascii")
        (work/"keys").replace(prior)
        stamp.write_text(signature,encoding="ascii")
        print(f"Prepared {len(rows)} active UI textures",flush=True)


if __name__=="__main__":
    import sys
    if sys.argv[1:]==["--portraits"]:
        installed_portraits()
    elif len(sys.argv)==4:
        interface(*sys.argv[1:])
    else:
        sys.exit("Expected --portraits or base regional variant, game assets and language.")
