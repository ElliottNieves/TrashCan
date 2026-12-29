"""Identify supported, already-readable retail files. Never import a package or licence."""
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile

import toolchain

US = "NPUA80247"
REGIONS = {US:"North America", "NPEA00122":"Europe / Australia",
           "NPJA00042":"Japan", "NPHA80058":"Asia"}
DEMO = {"NPEA90042","NPUA70047"}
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


def import_game(src,files,target):
    print("Preparing a private local copy",flush=True)
    for name,(item,(size,digest)) in files.items():
        # All destination names come from the reviewed manifest, never archive paths.
        dest=target/name
        if not dest.resolve().is_relative_to(target.resolve()):
            raise ValueError("Invalid destination.")
        if dest.is_file() and dest.stat().st_size==size and toolchain.sha(dest)==digest:
            continue
        if isinstance(item,Path) and item.resolve()==dest.resolve():
            raise ValueError("Game file changed during import. Please try again.")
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
                    if out.tell()!=size or h.hexdigest()!=digest:
                        raise ValueError("File changed during import. Please try again.")
                out.close()
                tmp.replace(dest)
            finally:
                out.close()
                tmp.unlink(missing_ok=True)
