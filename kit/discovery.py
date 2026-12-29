"""Identify local retail files by exact content, independent of names and layout.

Never extract a user's paths. Each matched input can only be imported under a
destination name in the kit manifest. The copy step checks the digest again.
"""
from collections import defaultdict
from contextlib import ExitStack
from pathlib import Path
from dataclasses import dataclass
import hashlib
import re
import stat
import tarfile
import tempfile
import zlib
import zipfile
import game_input as gi
import regions

# Only archive formats readable by the offline kit are offered for import.
TAR_SUFFIXES=(".tar",".tar.gz",".tgz",".tar.bz2",".tbz",".tbz2",".tar.xz",".txz")
MAX_SCAN=24*1024**3
MAX_MEMBERS=30000
MAX_ARCHIVES=32
ZIP_METHODS={zipfile.ZIP_STORED,zipfile.ZIP_DEFLATED,zipfile.ZIP_BZIP2,zipfile.ZIP_LZMA}

def safe_entry(name):
    name=name.replace("\\","/")
    if name.startswith("/") or ":" in name or ".." in name.split("/"):
        raise ValueError("Unsafe archive path. Choose the extracted game folder.")
    return "__MACOSX" not in name.split("/") and not name.split("/")[-1].startswith("._")

@dataclass
class Edition:
    title: str
    files: dict
    missing: list

    @property
    def art(self):
        return "PARAM.SFO" in self.files and "ICON0.PNG" in self.files

    @property
    def ready(self):
        return not self.missing and "USRDIR/EBOOT.elf" in self.files and self.title in regions.PROFILES

    def problem(self):
        if self.missing:
            main=[x for x in self.missing if not x.startswith("USRDIR/DATA_PACK/")]
            packs=[x.split("/")[-1] for x in self.missing if x.startswith("USRDIR/DATA_PACK/")]
            if packs:
                main.append(packs[0] if len(packs)==1 else str(len(packs))+" readable data files including "+packs[0])
            return self.title+" needs "+", ".join(main)+"."
        if "USRDIR/EBOOT.elf" not in self.files:
            return self.title+" regional assets verified."
        if not self.ready:
            return self.title+" files verified. Native build support is still in development."
        return self.title+" ready to build."

def expected(title):
    files=dict(gi.EDITION_INFO[title])
    files["USRDIR/EBOOT.elf"]=regions.RELEASES[title]["elf"]
    files.update({"USRDIR/DATA_PACK/"+name:sig for name,sig in regions.PACKS[title].items()})
    return files

def legitimate_file(name):
    return not name.lower().endswith((".rif",".rap",".pup",".pkg",".key",".pem",".pfx",".pfd",".log"))

class Collection(ExitStack):
    def __init__(self,*,assets_only=False):
        super().__init__()
        self.assets_only=assets_only
        self.wanted={t:expected(t) for t in gi.REGIONS}
        if assets_only:
            for files in self.wanted.values():
                del files["USRDIR/EBOOT.elf"]
        self.sizes=defaultdict(set)
        self.titles=defaultdict(set)
        for title,files in self.wanted.items():
            for name,(size,sha) in files.items():
                self.sizes[size].add(sha)
                self.titles[sha].add(title)
        for tag,files in gi.EDITION_INFO.items():
            if tag not in self.wanted:
                for size,sha in files.values():
                    self.sizes[size].add(sha)
        self.found={}
        self.seen=set()
        self.order=[]
        self.visited=set()
        self.count=0
        self.scanned=0
        self.notes=set()
        self.scratch=None
        self.parts=defaultdict(dict)
        self.archives=0

    def read(self,item):
        if isinstance(item,Path):
            return item.open("rb")
        archive,info=item
        return archive.open(info)

    def candidate(self,name,size):
        return (size in self.sizes and legitimate_file(name)
                and any(sha not in self.found for sha in self.sizes[size]))

    def account(self,size):
        self.scanned+=size
        if self.scanned>MAX_SCAN:
            raise ValueError("Too much unrelated data. Choose just the game folders or archives.")

    def record(self,item,size,sha):
        if sha not in self.sizes[size]:
            return
        self.found.setdefault(sha,item)
        # Shared western files must never invent a second installed edition.
        owners=self.titles[sha]
        if len(owners)==1:
            title=next(iter(owners))
            if title not in self.order:
                self.order.append(title)

    def consider(self,item,name,size):
        if not self.candidate(name,size):
            return
        self.account(size)
        with self.read(item) as stream:
            sha=hashlib.file_digest(stream,"sha256").hexdigest()
        self.record(item,size,sha)

    def temporary(self,stream,size):
        # Stream archives can only be walked once. Never use archive names on disk.
        if self.scratch is None:
            self.scratch=Path(self.enter_context(tempfile.TemporaryDirectory(prefix="trashcan-")))
        self.account(size)
        digest=hashlib.sha256()
        with tempfile.NamedTemporaryFile(dir=self.scratch,delete=False) as out:
            while block:=stream.read(1024*1024):
                if out.tell()+len(block)>size:
                    raise ValueError("Inconsistent archive size.")
                out.write(block)
                digest.update(block)
            if out.tell()!=size:
                raise ValueError("Truncated archive entry.")
        return Path(out.name),digest.hexdigest()

    def archive(self,path,kind,depth=0):
        if self.archives>=MAX_ARCHIVES:
            raise ValueError("Choose a smaller set of game archives.")
        self.archives+=1
        if kind=="tar":
            # Streaming avoids decompressing a large solid archive once per file.
            with tarfile.open(path,"r|*") as tar:
                for i,entry in enumerate(tar):
                    if i>=MAX_MEMBERS or tar.offset>MAX_SCAN:
                        raise ValueError("Large archive. Select the extracted game folder.")
                    if not entry.isreg() or entry.issparse() or not safe_entry(entry.name):
                        continue
                    if self.candidate(entry.name,entry.size):
                        with tar.extractfile(entry) as stream:
                            tmp,sha=self.temporary(stream,entry.size)
                        self.record(tmp,entry.size,sha)
                        if sha not in self.found:
                            tmp.unlink()
            return
        archive=self.enter_context(zipfile.ZipFile(path))
        if len(archive.filelist)>MAX_MEMBERS:
            raise ValueError("ZIP contains too many files. Select the extracted game instead.")
        for item in archive.filelist:
            name=item.filename
            if item.is_dir() or stat.S_ISLNK(item.external_attr>>16) or not safe_entry(name):
                continue
            nested=name.lower().endswith(".zip")
            if not nested and not self.candidate(name,item.file_size):
                continue
            if item.flag_bits&1 or item.compress_type not in ZIP_METHODS:
                self.notes.add("A ZIP entry uses encryption or unsupported compression. Extract the readable game folder first.")
                continue
            if nested:
                if depth>=2 or item.file_size>6*1024**3:
                    self.notes.add("Extract deeply nested or very large ZIPs first.")
                    continue
                with archive.open(item) as stream:
                    tmp,_=self.temporary(stream,item.file_size)
                self.archive(tmp,"zip",depth+1)
            else:
                self.consider((archive,item),name,item.file_size)

    def split_file(self,path,explicit):
        # PS3 FAT32 dumps often use .66600, .66601, ... . Simple numbered
        # byte splits also occur on transferred archives and large packs.
        match=re.fullmatch(r"(.+)\.(666\d\d|\d{3}|part\d{1,4})",path.name,re.I)
        if not match or not legitimate_file(match[1]):
            return
        tag=match[2].lower()
        prefix="666" if len(tag)==5 and tag.startswith("666") else "part" if tag.startswith("part") else ""
        key=(path.parent,match[1],prefix)
        group=self.parts[key]
        index=int(tag[len(prefix):])
        if index in group and group[index]!=path:
            raise ValueError("Two different parts have the same number. Choose one complete set.")
        group[index]=path
        if explicit and index in (0,1):
            width=len(tag)-len(prefix)
            for n in range(index+1,min(1024,10**width)):
                sibling=path.with_name(match[1]+"."+match[2][:len(prefix)]+str(n).zfill(width))
                if not sibling.is_file() or sibling.is_symlink():
                    break
                self.file(sibling)

    def join_parts(self):
        for (_,base,prefix),group in self.parts.items():
            first=0 if prefix=="666" or 0 in group else 1
            if len(group)<2 or sorted(group)!=list(range(first,first+len(group))):
                if prefix or base.lower().endswith((".zip",".sdat",".elf")):
                    self.notes.add("A numbered set appears incomplete. Include all parts in one folder.")
                continue
            paths=[group[n] for n in sorted(group)]
            size=sum(p.stat().st_size for p in paths)
            zipped=base.lower().endswith(".zip")
            if zipped:
                if size>6*1024**3:
                    self.notes.add("Large split ZIP. Select the extracted game folder.")
                    continue
            elif not self.candidate(base,size):
                continue
            self.account(size)
            if self.scratch is None:
                self.scratch=Path(self.enter_context(tempfile.TemporaryDirectory(prefix="trashcan-")))
            digest=hashlib.sha256()
            with tempfile.NamedTemporaryFile(dir=self.scratch,delete=False) as out:
                for part in paths:
                    with part.open("rb") as stream:
                        while block:=stream.read(1024*1024):
                            if out.tell()+len(block)>size:
                                raise ValueError("Split file changed during setup.")
                            digest.update(block)
                            out.write(block)
            tmp=Path(out.name)
            if zipped:
                try:
                    self.archive(tmp,"zip")
                except zipfile.BadZipFile:
                    self.notes.add("Could not join this ZIP. Include all parts or select the extracted folder.")
            else:
                self.record(tmp,size,digest.hexdigest())

    def file(self,path,explicit=False):
        if path in self.seen:
            return
        self.seen.add(path)
        self.count+=1
        if self.count>60000:
            raise ValueError("Too many files. Select the game folders or archives directly.")
        ext=path.suffix.lower()
        if ext==".zip" or path.name.lower().endswith(TAR_SUFFIXES):
            try:
                self.archive(path,"zip" if ext==".zip" else "tar")
            except (zipfile.BadZipFile,tarfile.TarError,EOFError,zlib.error,NotImplementedError):
                self.notes.add("Skipped an incomplete or unsupported archive. Select its extracted game folder.")
            return
        if ext in (".7z",".rar",".iso",".gz",".xz",".bz2",".pkg",".rap"):
            if explicit or ext in (".7z",".rar",".iso"):
                try:
                    gi.diagnose_file(path)
                except ValueError as exc:
                    self.notes.add(str(exc))
                else:
                    self.notes.add("Choose the extracted game folder or a standard ZIP.")
            return
        if not legitimate_file(path.name):
            return
        self.split_file(path,explicit)
        size=path.stat().st_size
        self.consider(path,path.name,size)
        if (path.name.lower()=="param.sfo" and size<=65536 and
                (explicit or (path.parent/"USRDIR").is_dir())):
            try:
                title,version=gi.identity(path.read_bytes())
            except ValueError:
                self.notes.add("Unrecognised PARAM.SFO. Include the original retail metadata.")
            else:
                if title not in self.wanted or version!="01.00":
                    self.notes.add(gi.region(title)+" "+title+" v"+version+" is unsupported. Choose the full retail release.")

    def folder(self,root):
        if root==Path(root.anchor):
            raise ValueError("Select a game folder instead of the entire drive.")
        skip={"$recycle.bin","system volume information",".git",".tools",".cache",".local",
              "dev_flash","savedata","ps2emu2_savedata","exdata","trophy","tropdir","__macosx"}
        def walk(path,depth):
            if path in self.visited:
                return
            self.visited.add(path)
            if len(self.visited)>5000:
                raise ValueError("Select a smaller folder containing the game files.")
            try:
                entries=sorted(path.iterdir(),key=lambda x:x.name.lower())
            except (PermissionError,FileNotFoundError):
                self.notes.add("A folder could not be read. Check file permissions.")
                return
            # Limit a complete console library to this game's title IDs.
            if path.name.lower()=="dev_hdd0" and (path/"game").is_dir():
                entries=[p for p in entries if p.name.lower()=="game"]
            elif path.name.lower()=="game" and path.parent.name.lower()=="dev_hdd0":
                known=[p for p in entries if p.name.upper() in self.wanted]
                if known:
                    entries=known
            for f in entries:
                if f.is_symlink() or (hasattr(f,"is_junction") and f.is_junction()):
                    continue
                if f.is_file():
                    try:
                        self.file(f)
                    except (PermissionError,FileNotFoundError):
                        self.notes.add("A file was missing or inaccessible. Check permissions or select a local copy.")
                elif path.name.lower()=="userfiles" and re.fullmatch(r"[0-9]{8}",f.name):
                    continue
                elif f.name.lower()=="home" and path.name.lower()=="dev_hdd0":
                    continue
                elif depth<16 and f.is_dir() and f.name.lower() not in skip:
                    walk(f,depth+1)
        walk(root,0)

    def scan(self,paths,elf=None):
        for raw in paths:
            path=Path(raw).resolve()
            if path.is_dir():
                self.folder(path)
            elif path.is_file():
                self.file(path,True)
                if path.name.lower() in ("eboot.elf","eboot.bin","param.sfo","icon0.png","pic1.png","gomi-rec") or path.parent.name.lower() in ("usrdir","data_pack","__comp__","__raw__"):
                    path=path.parent
                elif path.suffix.lower() in (".sdat",".dat") or not path.suffix:
                    path=path.parent
                else:
                    continue
            else:
                raise ValueError("The selected file or folder no longer exists.")
            # A user may point the picker at a file, USRDIR, or just a pack
            # directory. Only move up through recognised game subdirectories.
            while path.name.lower() in ("usrdir","data_pack","__comp__","__raw__"):
                path=path.parent
            if path not in self.visited and path.is_dir() and (
                    (path/"PARAM.SFO").is_file() or (path/"USRDIR").is_dir()):
                self.folder(path)
        self.join_parts()
        if elf and not self.assets_only:
            elf=elf.resolve()
            matches={info["elf"][1] for info in regions.RELEASES.values()
                     if elf.is_file() and legitimate_file(elf.name) and info["elf"][0]==elf.stat().st_size}
            sha=gi.toolchain.sha(elf) if matches else None
            if sha not in matches:
                raise ValueError("The selected executable is not a supported readable retail EBOOT.elf.")
            self.record(elf,elf.stat().st_size,sha)
            choice=next(iter(self.titles[sha]))
            self.order.remove(choice)
            self.order.insert(0,choice)
        for note in sorted(self.notes):
            print(note,flush=True)
        out=[]
        for t in self.order:
            files={}
            missing=[]
            for name,(size,sha) in self.wanted[t].items():
                if sha in self.found:
                    files[name]=(self.found[sha],(size,sha))
                else:
                    missing.append(name)
            for tag,extra in gi.EDITION_INFO.items():
                if tag.startswith(t+"-"):
                    for name,(size,sha) in extra.items():
                        if sha in self.found:
                            files[name]=(self.found[sha],(size,sha))
            item=Edition(t,files,missing)
            out.append(item)
        if not out:
            if self.assets_only and (self.found or not self.notes):
                raise ValueError("Add the matching PARAM.SFO, ICON0.PNG and readable DATA_PACK for this regional variant.")
            if self.found:
                raise ValueError("Recognised shared game data. Add the matching PARAM.SFO and readable EBOOT.elf to identify the regional variant.")
            if self.notes:
                raise ValueError(min(self.notes))
            raise ValueError("No recognised regional variant. Include PARAM.SFO, ICON0.PNG, a readable EBOOT.elf and the data packs.")
        return out
