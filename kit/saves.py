"""Local PC save slots. Only the game writes gameplay state.
The HLE's PARAM.PFD is a file list, never a console signature.
"""
import os
from pathlib import Path
import re
import shutil
import sys
import tempfile
import zipfile

BASES = ("NPUA80247", "NPEA00122", "NPJA00042", "NPHA80058")
DATA = Path("dev_hdd0/home/00000001/savedata")
FILES = {"GOMI-REC":2448, "PARAM.SFO":65536, "PARAM.PFD":256,
         "ICON0.PNG":2<<20, "PIC1.PNG":4<<20}
RECORD = "GOMI-REC"


def valid(name):
    return (bool(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 _-]{0,29}", name))
            and name == name.strip()
            and not re.fullmatch(r"CON|NUL|PRN|AUX|COM[0-9]|LPT[0-9]", name, re.I))


def safe(p):
    if p.is_symlink() or p.is_junction():
        raise ValueError("Linked folders or files cannot be used as save slots.")
    return p


def inside(root, *parts):
    for part in Path(*parts).parts:
        root = safe(root/part)
    return root


def files(record):
    values = {}
    for name, limit in FILES.items():
        p = safe(record/name)
        if p.is_file():
            if p.stat().st_size > limit:
                raise ValueError("Unexpected size for "+name)
            values[name] = p.read_bytes()
    return validate(values)


def validate(data):
    if (len(data.get(RECORD,b""))!=2448 or not data.get("PARAM.SFO",b"").startswith(b"\x00PSF")
            or data.get("PARAM.PFD",b"").splitlines()!=[b"GOMI-REC"]):
        raise ValueError("Incomplete PC save. Restore a backup into a new slot, or choose another slot.")
    return data


def publish(path, write, replace=False):
    fd,tmp = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd,"wb") as stream:
            write(stream)
        if replace:
            os.replace(tmp,path)
        else:
            if path.exists():
                raise FileExistsError("Choose a new file name. No existing backup was changed.")
            os.rename(tmp,path)
    finally:
        Path(tmp).unlink(missing_ok=True)


def backup(path, source, replace=False):
    data = files(source)
    def pack(stream):
        with zipfile.ZipFile(stream,"w",zipfile.ZIP_DEFLATED) as z:
            for key,value in data.items():
                z.writestr(source.name+"/"+key,value)
    publish(path,pack,replace)


def restore(path):
    if path.stat().st_size > 8<<20:
        raise ValueError("Choose a small TrashCan save ZIP.")
    with zipfile.ZipFile(path) as z:
        data = {}
        folder = None
        for item in z.infolist():
            prefix,_,key = item.filename.partition("/")
            if (prefix not in {x+"-AUTO-" for x in BASES} or folder not in (None,prefix)
                    or key not in FILES or key in data or item.file_size>FILES[key]):
                raise ValueError("Choose a TrashCan PC backup. Extra files are not supported.")
            folder = prefix
            data[key] = z.read(item)
    return folder,validate(data)


class Slots:
    def __init__(self, root, base):
        if base not in BASES:
            raise ValueError("Unknown base regional variant.")
        self.root, self.base = root,base
        self.home = safe(root/"saves")
        self.home.mkdir(exist_ok=True)
        self.index = safe(self.home/"active.txt")
        self.active = self.index.read_text("ascii").strip() if self.index.exists() else "Main"
        self.legacy = root/".local"/base/"run"/"gamedata"
        if not valid(self.active):
            raise ValueError("Invalid active save name. Select a slot again.")

    def slot(self,name):
        if not valid(name):
            raise ValueError("Use 1 to 30 letters A-Z, numbers, spaces, - or _. Start with a letter or number.")
        return safe(self.home/name)

    def list(self):
        names = {p.name for p in self.home.iterdir() if p.is_dir() and valid(p.name)}
        names.add("Main")
        return sorted(names,key=str.lower)

    def select(self,name):
        if name not in self.list():
            raise ValueError("Save slot not found. Select another slot.")
        self.slot(name)
        publish(self.index,lambda f:f.write(name.encode("ascii")),True)
        self.active = name

    def record(self):
        slot = self.slot(self.active)
        stored = inside(slot,DATA)
        found = []
        for base in BASES:
            item = inside(stored,base+"-AUTO-")
            if item.exists() and any(item.iterdir()):
                found.append(item)
        if len(found)>1:
            raise ValueError("Multiple saves found in one slot. Back them up separately before playing.")
        if found:
            return found[0]
        if self.active=="Main" and not (slot/"migrated").exists():
            legacy = inside(self.legacy,DATA,self.base+"-AUTO-")
            if legacy.exists() and any(legacy.iterdir()):
                return legacy
        return None

    def create(self,name,archive=None):
        dst = self.slot(name)
        if name.lower() in {n.lower() for n in self.list()} or dst.exists():
            raise ValueError("That save already exists. Choose a new name.")
        info = restore(archive) if archive else None
        with tempfile.TemporaryDirectory(dir=self.home,prefix=".import-") as tmp:
            staged = Path(tmp)/"new"
            staged.mkdir()
            if info:
                folder,content = info
                rec = staged/DATA/folder
                rec.mkdir(parents=True)
                for k,v in content.items():
                    (rec/k).write_bytes(v)
            staged.rename(dst)
        self.select(name)

    def prepare(self):
        slot = self.slot(self.active)
        if not slot.exists() and self.active!="Main":
            raise ValueError("The selected save is missing. Choose another slot.")
        source = self.record()
        slot.mkdir(exist_ok=True)
        target = inside(slot,DATA,self.base+"-AUTO-")
        if source:
            backup(safe(slot/"previous.zip"),source,True)
            if source!=target:
                target.parent.mkdir(parents=True,exist_ok=True)
                if source.is_relative_to(self.legacy):
                    with tempfile.TemporaryDirectory(dir=slot,prefix=".migration-") as tmp:
                        fresh=Path(tmp)/"savedata"
                        fresh.mkdir()
                        for key,value in files(source).items():
                            (fresh/key).write_bytes(value)
                        fresh.rename(target)
                else:
                    # Keep one record, including when the user rebuilds on another base.
                    source.rename(target)
        if self.active=="Main":
            safe(slot/"migrated").touch(exist_ok=True)
        return self.active

    def export(self,folder,region):
        if region not in BASES:
            raise ValueError("Unknown region.")
        if folder.resolve().is_relative_to(self.home.resolve()):
            raise ValueError("Choose a destination outside the live saves folder.")
        data = files(self.record())[RECORD]
        dest = folder/(region+"-AUTO-")
        dest.mkdir(exist_ok=False)
        publish(dest/RECORD,lambda f:f.write(data))


def main(argv):
    base,action,*args = argv
    slots = Slots(Path(__file__).resolve().parents[1],base)
    if action=="list":
        print(slots.active)
        record = slots.record()
        if record:
            print("Last saved "+__import__("datetime").datetime.fromtimestamp(
                safe(record/RECORD).stat().st_mtime).strftime("%d %b %Y, %H:%M") if safe(record/RECORD).is_file() else "Incomplete save")
        else:
            print("No progress saved yet")
        print(*slots.list(),sep="\n")
    elif action=="use":
        slots.select(args[0])
    elif action=="new":
        slots.create(args[0])
    elif action=="restore":
        slots.create(args[0],Path(args[1]))
    elif action=="prepare":
        print(slots.prepare())
    elif action in ("backup","export"):
        if not slots.record():
            raise ValueError("Wait for a save in the game before exporting.")
        if action=="backup":
            backup(Path(args[0]),slots.record())
        else:
            slots.export(Path(args[0]),args[1])
    else:
        raise ValueError("Unknown save operation.")


if __name__=="__main__":
    try:
        main(sys.argv[1:])
    except (ValueError,OSError,RuntimeError,zipfile.BadZipFile,EOFError) as e:
        sys.exit(str(e))
