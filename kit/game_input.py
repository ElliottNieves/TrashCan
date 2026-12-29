"""Identify supported, already-readable retail files. Never import a package or licence."""
from contextlib import contextmanager, nullcontext
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile
import zipfile

import toolchain

US = "NPUA80247"
REGIONS = {US:"North America", "NPEA00122":"Europe / Australia",
           "NPJA00042":"Japan", "NPHA80058":"Asia"}
DEMO = {"NPEA90042","NPUA70047"}
SFO = (1040,"73639c7255136dd98220bea6aba65aca69f48e02c752992f1fc8ab87e234eafa")
ICON = (114328,"03b8e664025e135ada473a9a1f5b6746b511eaf1566ac473ee332442ecdee2bc")
EXE = (8806736,"59863797fa4337715885994836bfe34a2e4b9ec6a171638f68d75b61b842d6f1")
EDITION_INFO = json.loads(Path(__file__).with_name("editions.json").read_text())
DATA = json.loads(Path(__file__).with_name("pack.json").read_text())


def region(title):
    if title in DEMO:
        return "Demo"
    return REGIONS.get(title, "Unrecognised release")


def identity(raw):
    if len(raw)<20 or raw[:4]!=b"\0PSF":
        raise ValueError("Invalid PARAM.SFO. Choose a complete game folder.")
    keys,values,count = struct.unpack_from("<III",raw,8)
    if not (20+16*count<=keys<values<=len(raw)):
        raise ValueError("Invalid PARAM.SFO table.")
    fields={}
    for j in range(count):
        key,kind,size,capacity,pos=struct.unpack_from("<HHIII",raw,20+16*j)
        if keys+key>=values or values+pos+size>len(raw) or size>capacity:
            raise ValueError("Invalid PARAM.SFO entry.")
        name=raw[keys+key:values].split(b"\0",1)[0]
        if name in (b"TITLE_ID",b"APP_VER",b"VERSION"):
            fields[name]=raw[values+pos:values+pos+size].split(b"\0",1)[0].decode("ascii","replace")
    title=fields.get(b"TITLE_ID","")
    version=fields.get(b"APP_VER") or fields.get(b"VERSION","")
    if not re.fullmatch(r"[A-Z0-9]{9}",title) or not re.fullmatch(r"\d{2}\.\d{2}",version):
        raise ValueError("Missing game ID or version in PARAM.SFO.")
    return title,version


def diagnose_file(path):
    suffix=path.suffix.lower()
    if suffix==".rap":
        raise ValueError("A RAP is a licence, not game data. Choose the readable game folder. The licence was not opened.")
    if suffix==".pkg":
        with path.open("rb") as stream:
            head=stream.read(128)
        found=re.search(rb"-([A-Z]{4}\d{5})_",head) if head.startswith(b"\x7fPKG") else None
        title=found[1].decode("ascii") if found else None
        label=region(title)+" ("+title+")" if title else "PS3"
        raise ValueError(label+" package detected. Setup reads already decrypted game files only. Choose a folder or ZIP instead.")
    if suffix in (".iso",".rar",".7z"):
        raise ValueError("This PSN release needs an extracted game folder or a standard ZIP.")


def directory(path):
    if path.is_file():
        if path.name.lower()=="param.sfo":
            path=path.parent
        elif path.name.lower() in ("eboot.elf","eboot.bin"):
            path=path.parent
        else:
            raise ValueError("Select the game folder, PARAM.SFO, EBOOT.elf or a ZIP.")
    if path.name.lower()=="data_pack":
        path=path.parent
    if path.name.lower()=="usrdir":
        path=path.parent
    if (path/"PARAM.SFO").is_file():
        return path
    for folder in [path,path/"game",path/"dev_hdd0/game",path/"PS3_GAME"]:
        if (folder/"PARAM.SFO").is_file():
            return folder
        for title in REGIONS:
            if (folder/title/"PARAM.SFO").is_file():
                return folder/title
    raise ValueError("No supported game installation found. Choose the folder with PARAM.SFO and USRDIR.")


def zip_entries(archive):
    if len(archive.filelist)>10000:
        raise ValueError("Choose a ZIP with just one game folder.")
    entries={}
    for info in archive.filelist:
        name=info.filename.replace("\\","/")
        if name.startswith("/") or ":" in name or ".." in name.split("/"):
            raise ValueError("Unsafe archive path.")
        if info.is_dir() or name.startswith("__MACOSX/"):
            continue
        name=name.removeprefix("./").lower()
        if name in entries:
            raise ValueError("Duplicate filenames in archive.")
        entries[name]=info
    roots=[name[:-9] for name in entries if name.split("/")[-1]=="param.sfo" and
           (name[:-9]+"icon0.png" in entries or any(k.startswith(name[:-9]+"usrdir/") for k in entries))]
    if len(roots)!=1:
        raise ValueError("Choose a ZIP containing one game folder with PARAM.SFO and ICON0.PNG.")
    root=roots[0]
    return {k[len(root):]:v for k,v in entries.items() if k.startswith(root)}


class Source:
    def __init__(self,path,archive=None):
        self.archive=archive
        self.folder=None if archive else directory(path)
        self.files=zip_entries(archive) if archive else {}

    def item(self,name):
        if self.archive:
            return self.files.get(name.lower())
        p=self.folder/name
        if not p.is_file():
            return None
        if not p.resolve().is_relative_to(self.folder):
            raise ValueError("Game file points outside its folder.")
        return p

    def length(self,item):
        return item.file_size if self.archive else item.stat().st_size

    def read(self,item):
        if self.archive:
            if item.flag_bits&1 or item.compress_type not in (zipfile.ZIP_STORED,zipfile.ZIP_DEFLATED):
                raise ValueError("Use a standard unencrypted ZIP with Store or Deflate compression.")
            return self.archive.open(item)
        return item.open("rb")

    def digest(self,item):
        with self.read(item) as stream:
            return hashlib.file_digest(stream,"sha256").hexdigest()


def inputs(paths):
    """A parent folder may contain multiple installed editions."""
    for path in paths:
        path=path.resolve()
        roots=[]
        if path.is_dir() and not (path/"PARAM.SFO").is_file():
            for parent in (path,path/"game",path/"dev_hdd0/game"):
                roots.extend(parent/title for title in REGIONS if (parent/title/"PARAM.SFO").is_file())
        yield from roots or [path]


@contextmanager
def source(path):
    path=path.resolve()
    if path.is_file():
        diagnose_file(path)
    elif not path.is_dir():
        raise ValueError("Game folder or file not found.")
    zipped=path.is_file() and path.suffix.lower()==".zip"
    try:
        with (zipfile.ZipFile(path) if zipped else nullcontext()) as archive:
            yield Source(path,archive)
    except zipfile.BadZipFile as e:
        raise ValueError("Invalid or incomplete ZIP.") from e


def art_files(src):
    # The XMB image and metadata are independent of the executable and SDATs.
    param=src.item("PARAM.SFO")
    if not param or src.length(param)>65536:
        raise ValueError("Missing or invalid PARAM.SFO.")
    with src.read(param) as stream:
        title,version=identity(stream.read(65536))
    if title not in EDITION_INFO or version!="01.00":
        raise ValueError(region(title)+" "+title+" "+version+" is not a recognised retail edition.")
    files={}
    for name,(size,digest) in EDITION_INFO[title].items():
        item=src.item(name)
        if not item or src.length(item)!=size or src.digest(item)!=digest:
            raise ValueError(title+" needs its original "+name+" for regional artwork.")
        files[name]=(item,(size,digest))
    return title, files


def extra_icons(src,title):
    # Some retail versions include alternate XMB icons in multiple languages.
    files={}
    for variant,info in EDITION_INFO.items():
        if not variant.startswith(title+"-"):
            continue
        for name,(size,digest) in info.items():
            for key in (name,"USRDIR/DATA_PACK/__RAW__/"+name):
                item=src.item(key)
                if item and src.length(item)==size and src.digest(item)==digest:
                    files[name]=(item,(size,digest))
                    break
    return files


def has_art(root,choice):
    title=choice.split("-",1)[0]
    if title not in REGIONS or choice not in EDITION_INFO:
        return False
    for parent in (root/"original",root/".local/editions"):
        folder=parent/title
        if all((folder/name).is_file() and (folder/name).stat().st_size==size and
               toolchain.sha(folder/name)==digest for key in {title,choice}
               for name,(size,digest) in EDITION_INFO[key].items()):
            return True
    return False


def protected_inputs(src):
    def wrapped(name,magic):
        item=src.item(name)
        if item:
            with src.read(item) as f:
                return f.read(4)==magic
        return False
    errors=[]
    if not src.item("USRDIR/EBOOT.elf") and wrapped("USRDIR/EBOOT.BIN",b"SCE\0"):
        errors.append("EBOOT.elf")
    if wrapped("USRDIR/DATA_PACK/__Comp__/Title_Res.sdat",b"NPD\0"):
        errors.append("readable DATA_PACK files")
    return errors


def check(src,elf=None,compare=False):
    param=src.item("PARAM.SFO")
    if not param or src.length(param)>65536:
        raise ValueError("Missing or invalid PARAM.SFO.")
    with src.read(param) as stream:
        raw=stream.read(65536)
    title,version=identity(raw)
    print(f"Detected {region(title)}  /  {title}  /  v{version}",flush=True)
    if title not in REGIONS:
        raise ValueError(region(title)+". Choose the full retail release.")
    if not compare:
        missing=protected_inputs(src)
        if elf and "EBOOT.elf" in missing:
            missing.remove("EBOOT.elf")
        if missing:
            raise ValueError(title+" needs "+" and ".join(missing)+" for a standalone build.")
    supported=title==US and version=="01.00" and hashlib.sha256(raw).hexdigest()==SFO[1]
    if not compare and (version!="01.00" or (title==US and not supported)):
        raise ValueError(f"{region(title)} {title} v{version} has no matching build profile.")
    files={"PARAM.SFO":(param,(len(raw),hashlib.sha256(raw).hexdigest()))}
    missing=changed=matches=0
    # Alternate editions may use different preview art. The player still needs
    # the verified executable and matching game data for its address-specific hooks.
    previews={"ICON0.PNG","USRDIR/DATA_PACK/__RAW__/ICON0.PNG","USRDIR/DATA_PACK/__RAW__/PIC1.PNG"}
    for name,signature in [("ICON0.PNG",ICON)]+[("USRDIR/DATA_PACK/"+k,v) for k,v in DATA.items()]:
        item=src.item(name)
        if not item:
            if not compare:
                raise ValueError("Missing "+name+". Select the complete decrypted game folder.")
            missing+=1
            continue
        if title!=US and not compare and name in previews:
            if src.length(item)>8*1024*1024:
                raise ValueError("Preview image is too large: "+name)
            with src.read(item) as stream:
                header=stream.read(24)
            if len(header)!=24 or not header.startswith(b"\x89PNG\r\n\x1a\n") or not all(0<n<=4096 for n in struct.unpack(">II",header[16:24])):
                raise ValueError("Invalid preview image: "+name)
            signature=(src.length(item),src.digest(item))
        if src.length(item)!=signature[0] or src.digest(item)!=signature[1]:
            if not compare:
                raise ValueError(f"{title} differs in {name}. A verified regional profile is needed before this edition can load.")
            changed+=1
        else:
            matches+=1
            files[name]=(item,signature)
    executable=None
    if elf:
        if not elf.is_file() or elf.suffix.lower() not in (".elf",".bin") or elf.stat().st_size!=EXE[0] or toolchain.sha(elf)!=EXE[1]:
            raise ValueError("The selected executable does not match US 01.00.")
        executable=elf
    else:
        for name in ("USRDIR/EBOOT.elf","USRDIR/EBOOT.BIN"):
            item=src.item(name)
            if item and src.length(item)==EXE[0] and src.digest(item)==EXE[1]:
                executable=item
                break
    if compare:
        return dict(title=title,version=version,region=region(title),matches=matches,changed=changed,
                    needs=protected_inputs(src),
                    missing=missing,us_executable=bool(executable),verified=supported and bool(executable) and not changed+missing)
    if not executable:
        raise ValueError(f"{title} needs a compatible, already-readable executable. No verified match was found.")
    files["USRDIR/EBOOT.elf"]=(executable,EXE)
    print(f"Verified {len(files)} files",flush=True)
    return title,files


def import_game(src,files,target):
    print("Preparing a private local copy",flush=True)
    for name,(item,(size,digest)) in files.items():
        # All destination names come from the reviewed manifest, never archive paths.
        dest=target/name
        if not dest.resolve().is_relative_to(target.resolve()):
            raise ValueError("Invalid destination.")
        if isinstance(item,Path) and item.resolve()==dest.resolve():
            continue
        if dest.is_file() and dest.stat().st_size==size and toolchain.sha(dest)==digest:
            continue
        dest.parent.mkdir(exist_ok=True,parents=True)
        with tempfile.NamedTemporaryFile(dir=dest.parent,delete=False) as out:
            tmp=Path(out.name)
            try:
                with (item.open("rb") if isinstance(item,Path) else src.read(item)) as stream:
                    h=hashlib.sha256()
                    while block:=stream.read(1024*1024):
                        if out.tell()+len(block)>size:
                            raise ValueError("Game file grew during import.")
                        out.write(block)
                        h.update(block)
                    if h.hexdigest()!=digest:
                        raise ValueError("File changed during import. Please try again.")
                out.close()
                tmp.replace(dest)
            finally:
                out.close()
                tmp.unlink(missing_ok=True)
