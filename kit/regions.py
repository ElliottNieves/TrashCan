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

# Local render-target offsets on the western build. Japan and Asia allocate
# this exact set of RSX surfaces 32 MiB earlier. The three CPU-visible fluid
# fields use a different allocation. Only translate renderer comparisons,
# never addresses in the game, shader hashes, texture IDs or job descriptors.
_VIDEO_TARGETS = frozenset((
    0x06839000, 0x06a59000, 0x06c79000, 0x06f19000,  # scene and copies
    0x07139000, 0x071b9000, 0x07239000, 0x072b9000,  # focus
    0x07339000, 0x07439000, 0x07839000, 0x07b39000,  # shadow depth and moments
    0x07e39000, 0x08019000, 0x081f9000, 0x083d9000,  # liquid pairs
    0x085b9000, 0x08799000, 0x08979000, 0x08b59000,
    0x08d39000, 0x08f59000, 0x08f99000, 0x08fa9000,  # depth and small targets
))
_FLUID_FIELDS = (0x02608400, 0x02688400, 0x02708400)
_RENDER_ADDRESS = re.compile(rb"\b0x([0-9a-fA-F]{8})(?=[uU]?\b)")


def _eastern_surfaces(name,raw):
    if not (name.startswith(("pose_", "hk_flicker_", "hk_drops", "water_", "overlay_"))
            or name in ("artpack.inc","fluid.cmake","fluid.inc","hk_shadows.h",
                        "liquid_lines.inc","oil_surface_draw.inc","packed_depth.inc","pass_trace.inc",
                        "resolution.cmake","scene_msaa.cmake","scene_msaa.inc","smooth_focus.inc",
                        "unused_srv.h")):
        return raw
    def offset(match):
        address=int(match[1],16)
        if address in _VIDEO_TARGETS:
            return b"0x%08x" % (address-0x02000000)
        if address in _FLUID_FIELDS:
            return b"0x%08x" % (address-0xc00)
        return match[0]
    return _RENDER_ADDRESS.sub(offset,raw)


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
            # Each eastern profile includes its own SPU job locations and PPU hooks.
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
            raw=_eastern_surfaces(name,raw)
            if name=="jobs.json":
                return json.dumps(self.jobs,indent=2).encode()
            if name=="grid_codegen.py":
                # Only translate the twelve reviewed grid job addresses. The
                # per-loop hashes and the serial/water image IDs are independent.
                grid={int(x,16):int(y,16) for x,y in p["grid"].items()}
                def grid_site(m):
                    value=grid.get(int(m[0],16))
                    return hex(value).encode() if value is not None else m[0]
                return re.sub(rb"\b0x[0-9a-f]{6}\b",grid_site,raw)
            if name in ("fast.cmake","havok_cache.inc"):
                # These IDs and fingerprints guard thread reuse and a byte-for-byte
                # image cache only. Never apply western arithmetic kernels here.
                for old,new in (("281619384","447044336"),("298404646","408817562"),
                                ("C0C35264244B9928","F597C389312F59B6"),
                                ("A6D1C34412A16AA3","9B3817DEAF889466"),
                                ("145620u","147548u"),("94108u","95644u")):
                    raw=raw.replace(old.encode(),new.encode()).replace(old.lower().encode(),new.lower().encode())
            if name=="water_list.h":
                # Eastern water and oil use the same descriptor and record
                # stride, with a different 14,288-byte worker at a new EA.
                worker=self.jobs["spujob_2D7C031E09BFE913_14288.bin"]
                addr=hex(int(worker,16)+0x10000).encode()
                return raw.replace(b"381876067",b"304359539").replace(
                    b"0x65ea80",addr).replace(b"0x03750008",b"0x037d0008")
            if name in ("fast.cmake","stage_workload.cmake","stage_job.cmake",
                        "stage_store.inc","job_timing.inc"):
                # Both eastern programs dispatch the same 81,408-byte
                # graphics worker at different addresses. Keep the cache
                # lookup, full-byte validation, runner and dispatch guard in
                # sync. This does not enable western FIFO or DMA shortcuts.
                key = "spujob_6DFBD85FE76CEB3F_81408.bin"
                address = int(self.jobs[key], 16) + 0x10000
                raw = raw.replace(b"664d80", f"{address:x}".encode())
                raw = raw.replace(b"309104537", b"303656094")
                raw = raw.replace(b"0xA4084A2A2EE2BFB4ull", b"0x6DFBD85FE76CEB3Full")
            if name=="water_ppu.cmake":
                # The extra actor diagnostics are for US replay fixtures only.
                raw=raw[:raw.index(b"# Observe the isolated")]
            if name=="delivery.cmake":
                # Disable US-specific wait hints. Guest sleeps and checks remain.
                for site in (b'0x72420',b'0x7211c',b'0x72088',b'0x43f84'):
                    raw=raw.replace(b'ctx->lr=='+site,b'false')
            if name not in ("prepare_jobs.py","native_atrac.cmake","resc.cpp","delivery.cmake",
                            "practice.cmake","practice_items.cmake","water_ppu.cmake",
                            "voice_defer.h","voice_defer.cmake","voice_wait.cmake",
                            "ppu_hot.cmake","ppu_permute.py","hot_stage.cmake",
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
