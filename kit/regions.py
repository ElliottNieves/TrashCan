"""Validated per-release addresses and translation checks. No game bytes here."""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parent
US = "NPUA80247"
EU = "NPEA00122"
JP = "NPJA00042"
ASIA = "NPHA80058"
RELEASES = json.loads((ROOT/"regions/releases.json").read_text())
PACKS = {key:json.loads((ROOT/info["pack"]).read_text()) for key,info in RELEASES.items()}
PROFILES = {US:{"code_end":"0x50b684"}}
for title in (EU,JP,ASIA):
    path = ROOT/"regions"/(title+".json")
    PROFILES[title] = json.loads(path.read_text())

class Layout:
    """Resolve local templates before matching them to the local translation."""
    def __init__(self,title):
        self.title=title
        self.profile=PROFILES[title]
        if title==US:
            return
        p=self.profile
        self.eastern=p.get("eastern",False)
        self.mapped={int(x,16):int(y,16) for part in ("data","pcs") for x,y in p.get(part,{}).items()}
        if self.eastern:
            self.mapped.update({int(x,16):int(y,16) for x,y in p["grid"].items()})
            # Different SPU builds, including a different water job size. Only the
            # two reviewed decoder sites are patched in the PPU translation.
            self.jobs={key:hex(int(value,16)+p["job_delta"])
                       for key,value in json.loads((ROOT/p["jobs"]).read_text()).items()}
            return
        jobs=json.loads((ROOT.parent/"src/jobs.json").read_text())
        self.job_offsets={int(x,16):int(x,16)+p["job_delta"] for x in jobs.values()}
        for addr in [*self.job_offsets,0x675d00,0x699600,0x6b2780,0x6c2e00]:
            self.mapped[addr+0x10000]=addr+0x10000+p["job_delta"]

    def apply(self,name,raw):
        if self.title==US:
            return raw
        p=self.profile
        if self.eastern:
            if name=="jobs.json":
                return json.dumps(self.jobs,indent=2).encode()
            if name in ("fast.cmake","havok_cache.inc"):
                # These IDs and fingerprints guard thread reuse and a byte-for-byte
                # image cache only. Never apply western arithmetic kernels here.
                for old,new in (("281619384","447044336"),("298404646","408817562"),
                                ("C0C35264244B9928","F597C389312F59B6"),
                                ("A6D1C34412A16AA3","9B3817DEAF889466"),
                                ("145620u","147548u"),("94108u","95644u")):
                    raw=raw.replace(old.encode(),new.encode()).replace(old.lower().encode(),new.lower().encode())
            if name=="delivery.cmake":
                start=raw.index(b'set(original "${RECOMP_DIR}/ppu_recomp_001')
                end=raw.index(b'if(TP_AVX2 AND CMAKE_CXX_COMPILER_ID MATCHES',start)
                raw=raw[:start]+raw[end:]
                # Disable US-specific wait hints. Guest sleeps and checks remain.
                for site in (b'0x72420',b'0x7211c',b'0x72088',b'0x43f84'):
                    raw=raw.replace(b'ctx->lr=='+site,b'false')
            if name not in ("prepare_jobs.py","native_atrac.cmake","resc.cpp","delivery.cmake",
                            "parallel.inc","fast.cmake","havok_cache.inc","flag_watch.inc"):
                return raw
        if name=="jobs.json":
            locations={key:hex(self.job_offsets[int(addr,16)]) for key,addr in json.loads(raw).items()}
            return json.dumps(locations,indent=2).encode()
        if name=="prepare_jobs.py":
            for address in (0x6d1598,0x6d15fc):
                raw=raw.replace(hex(address).encode(),hex(address+p["table_delta"]).encode())
            return raw
        if name=="ppu_permute.py":
            for key,old in [("001",(111,140)),("027",(284,474))]:
                text=("%d,%d"%old).encode()
                raw=raw.replace(text,("%d,%d"%tuple(p["permutes"][key])).encode())
            return raw
        if Path(name).suffix not in (".h",".inc",".cmake",".cpp",".py"):
            return raw
        s=raw.decode("utf8")
        if name in p.get("units",{}):
            old,new=p["units"][name]
            s=s.replace("ppu_recomp_"+old,"ppu_recomp_"+new)
        for old,new in p.get("toc",{}).get(name,{}).items():
            s=s.replace(old,new)
        def translate(m):
            x=m[1]
            y=self.mapped.get(int(x,16))
            if y is None:
                return x
            text=format(y,"x").zfill(len(x))
            return text.upper() if x.isupper() or len(x)==8 else text
        s=re.sub(r"(?:(?<=0x)|(?<=func_)|(?<=loc_)|(?<=\s))([0-9A-Fa-f]{5,8})(?![a-fA-F0-9])",translate,s)
        if name=="hk_get.cmake":
            # Verify the same generated routine after undoing the stage
            # address relocation in the string being hashed only.
            at='    string(SHA256 digest'
            check='    string(REPLACE "0x%x" "0x664d80" body "${body}")\n'%self.mapped[0x664d80]
            s=s.replace(at,check+at)
        if name=="practice.cmake":
            # The two pairs of reach checks move by different page offsets.
            s=s.replace('if(site MATCHES "^8[24]")','if(site STREQUAL "8268" OR site STREQUAL "84C0")')
            for n in ("8268","84C0","8B68","8C80","7F28","8644"):
                s=s.replace(n,f'{self.mapped[int("c"+n,16)]&65535:04X}')
        return s.encode()
