"""Resolve regional artwork, sound and UI language from verified local retail data.

The originals are never patched. Work on private VFS files, using only records
already in the installed game. Keep the code, game ID and saves on the build
edition even when a different title treatment is selected.
"""
from pathlib import Path
import hashlib
import json
import shutil
import struct
import tempfile
import zlib

import game_input
import regions
import pack_overlay as overlay

# PS3 language, texture suffix, model-description suffix, manual directory
LANGUAGES = {
    "en": ("us", "us", "us"),
    "en-gb": ("uk", "uk", "uk"),
    "ja": ("", "Japan", "jp"),
    "fr": ("fr", "fr", "fr"),
    "de": ("ge", "ge", "ge"),
    "it": ("it", "it", "it"),
    "es": ("sp", "sp", "sp"),
    "nl": ("du", "du", "du"),
    "pt": ("po", "po", "po"),
    "ko": ("kr", "Hangul", "ah"),
    "zh-t": ("cn", "Chaina", "ac"),
    "ru": ("ru", "ru", "ru"),
    "fi": ("fi", "fi", "fi"),
    "sv": ("sw", "sw", "sw"),
    "da": ("da", "da", "da"),
    "no": ("no", "no", "no"),
}

# First-column model keys, not replacement models. The western releases share
# the same title. Asia has three logo treatments, independent of UI text.
WEST = b"OUBEI_TITLE_HOKUBEI_LOGO"
MODELS = {"NPJA00042": b"TITLE_HAIKEI_TITLE_HAIKEI",
          "NPHA80058": b"TITLE_ASIAEIGO_TITLE_ASIAEIGO",
          "NPHA80058-ko": b"TITLE_HANGLE_TITLE_HANGLE",
          "NPHA80058-zh-t": b"TITLE_HANTAI_TITLE_HANTAI"}
TITLE = "__Comp__/Title_Res.sdat"
INDEX = "__Comp__/Scene_Others.sdat"
RELAY = b"Title_Relay_Series.dat"


def records(blob):
    """Read directory fields without decoding texture or simulation data."""
    if len(blob)<16:
        raise ValueError("Incomplete game data header.")
    count, = struct.unpack_from("<I", blob)
    pos = 16
    if count > (len(blob)-pos)//144:
        raise ValueError("Expected a readable game data pack.")
    for _ in range(count):
        obj, name, mode, size, stored = struct.unpack_from("<64s64sIII", blob, pos)
        end = pos + 144 + (stored if mode else size)
        if mode not in (0, 1) or end > len(blob):
            raise ValueError("Invalid game data record.")
        yield obj.split(b"\0",1)[0], name.split(b"\0",1)[0], pos, end
        pos = end
    if pos != len(blob):
        raise ValueError("Unexpected trailing bytes in game data.")


def set_title(blob, pos, end, model):
    """Swap just the two alias fields in the existing single-block relay table."""
    start = pos + 144
    magic, version, blocks, size, stored, length, raw, offset = struct.unpack_from(
        ">4sHHIIHHI",blob,start)
    if (magic,version,blocks,stored,raw,offset) != (b"segs",5,1,end-start,size,33):
        raise ValueError("Unexpected title index format.")
    start += 32
    original = zlib.decompress(blob[start:start+length], -15)
    lines = original.split(b"\r\n")
    if len(original) != size or lines.count(WEST) != 1 or lines.count(model) != 1:
        raise ValueError("Selected title model is missing from this regional variant.")
    a,b = lines.index(WEST),lines.index(model)
    lines[a],lines[b] = lines[b],lines[a]
    updated = b"\r\n".join(lines)
    payload = zlib.compress(updated,9,wbits=-15)
    if len(updated)!=size or len(payload)>end-start:
        raise ValueError("Title index exceeds its original allocation.")
    struct.pack_into(">H",blob,start-16,len(payload))
    blob[start:end] = payload.ljust(end-start,b"\0")


def localized(obj, name, lang, edition=game_input.US):
    """Return the lookup key of a counterpart in the same game archive."""
    code, desc, manual = LANGUAGES[lang]
    # The unsuffixed Press Start is a duplicate of the Portuguese texture.
    if name=="press_start_us.dds":
        if lang=="ja":
            return None
        # The title card includes the publishing imprint in the texture.
        if edition==game_input.US and lang in ("fr","es"):
            return obj,"press_start_us_"+code+".dds"
    if obj == "manual_us" and name.startswith("manual_us_"):
        return "manual_"+manual, name.replace("manual_us_", "manual_"+manual+"_", 1)
    if name.endswith("_desc_model_us.dat"):
        return obj, name[:-6] + desc.lower() + ".dat"
    if lang in ("ko","zh-t"):
        if name in ("ma_us.dds","boss_info_us.dds"):
            return obj, name.replace("_us.", "_"+manual+".")
        if name.startswith("ss_mission") and name.endswith("_en.dds"):
            return obj, name[:-6]+code+".dds"
    if name == "networds_en.dat":
        return obj, "networds"+("_en_uk" if code=="uk" else "_"+code if code else "")+".dat"
    # The result atlas has two naming schemes. The US player uses the suffix
    # form. The Asian variants place the locale before the page number.
    if name.startswith("res_tex_us_"):
        return None
    if name.startswith("res_tex_") and name.endswith("_us.dds") and code in ("cn","kr"):
        return obj,"res_tex_"+code+"_"+name[8:-7]+".dds"
    if name.startswith(("eula_", "kidou_us_")):
        return None
    if "_us." in name or "_us_" in name:
        if name.endswith(("_us_fr.dds","_us_sp.dds")):
            return None
        return obj, name.replace("_us", "_"+code if code else "",1)
    return None


def adapt(blob, key, edition, language):
    # Exchange fixed-size directory keys. All record boundaries, compression,
    # texture payloads, geometry, physics and file sizes remain unchanged.
    entries = {}
    changes = 0
    model = MODELS.get(edition) if key==TITLE else None
    for group, name, pos, end in records(blob):
        if model and name==RELAY:
            set_title(blob,pos,end,model)
            changes += 1
            model = None
        pair = group.decode("ascii","replace").lower(), name.decode("ascii","replace").lower()
        entries[pair] = pos if pair not in entries else None
    if model:
        raise ValueError("Missing title relay table.")
    if language=="en":
        return changes
    seen = set()
    for (group,name), left in entries.items():
        target = localized(group,name,language,edition)
        if not target:
            continue
        right = entries.get(target)
        if left is None or right is None or left==right:
            continue
        if left in seen or right in seen:
            raise ValueError("Ambiguous language mapping in "+key)
        seen.update((left,right))
        blob[left:left+128],blob[right:right+128] = blob[right:right+128],blob[left:left+128]
        changes += 1
    return changes


def install_file(path, source, replacement=None):
    path.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as stream:
        tmp=Path(stream.name)
        try:
            if replacement is None:
                with source.open("rb") as src:
                    shutil.copyfileobj(src,stream,1024*1024)
            else:
                stream.write(replacement)
            stream.close()
            tmp.replace(path)
        finally:
            stream.close()
            tmp.unlink(missing_ok=True)


class Mixer:
    def __init__(self,root,base,art,lang,available):
        self.root=root
        self.base=base
        self.art=art
        self.lang=lang
        self.eastern=base in overlay.EASTERN
        selected=art.split("-",1)[0]
        self.sound_source=selected if selected in available else base
        self.texture_source=selected if selected!=base and selected in available and (
            self.eastern or selected in overlay.EASTERN) else None
        self.west=next((t for t in (selected,base,*overlay.WESTERN)
                        if t in available and t in overlay.WESTERN),None)
        self.east=next((t for t in (base,*overlay.EASTERN)
                        if t in available and t in overlay.EASTERN),None)
        self.graft=self.eastern and selected in overlay.WESTERN and self.west
        self.common={}
        self.art_count=0
        self.siblings={}
        self.shared_art={}
        self.fallbacks=set()
        self.native=(base==regions.US and lang=="en" or base==regions.JP and lang=="ja"
                     or base==regions.ASIA and lang=="en" and not self.west)
        if self.eastern and not self.west and lang not in ("ja","en","ko","zh-t"):
            raise ValueError("Install US or European game data for this translation.")
        if self.eastern and self.west and (not self.native or self.texture_source==self.west):
            common=self.donor(self.west,overlay.COMMON)
            if not self.native:
                self.common=self.sources(common)
            if self.texture_source==self.west:
                self.shared_art={k:v for k,v in common.items() if overlay.art_slot(*k)}
        elif not self.eastern and self.texture_source:
            shared=self.donor(self.texture_source,"__Comp__/Title_Tex.sdat")
            self.shared_art={k:v for k,v in shared.items() if overlay.art_slot(*k)}

    def donor(self,title,key):
        if not title or key not in regions.PACKS[title]:
            return {}
        blob=overlay.read_verified(self.root/"original"/title,key,regions.PACKS[title])
        return {pair(g,n):blob[a:b] for g,n,a,b in records(blob)}

    def sources(self,entries,*,native=False):
        # Retain only the requested language, even for a large common pack.
        result={}
        seeds=set(entries)
        if native or not self.west:
            seeds={z for k in entries if (z:=overlay.native_keys(*k))}
        for group,name in sorted(seeds):
            spec=overlay.variants(group,name,self.lang,self.art,localized)
            if not spec:
                continue
            family,requests=spec
            source=next((entries[k] for k in requests if k in entries),None)
            if source is None:
                continue
            for key in family:
                if self.base!=regions.US or key==(group,name):
                    result[key]=source
        return result

    def text(self,key,entries,donor):
        if self.native or not (key.endswith(("_Tex.sdat","_Res.sdat")) or key==INDEX):
            return {}
        corpus=entries
        if self.eastern and self.west:
            corpus=donor if self.texture_source==self.west and key.endswith("_Tex.sdat") else self.donor(self.west,key)
        chosen=self.common.copy()
        chosen.update(self.sources(corpus))
        if self.eastern and self.west:
            # Asia also has a handful of native-language slots with no US
            # suffix. Fill those only if they are unavailable in the donor.
            for k,v in self.sources(entries,native=True).items():
                chosen.setdefault(k,v)
        if self.lang=="ja" and self.east and key in ("__Comp__/Title_Tex.sdat","__Comp__/Menu_Tex.sdat"):
            # Most western copies use Portuguese in the unsuffixed slot.
            source=entries if self.eastern else self.donor(self.east,key)
            value=source.get(("pressstart","press_start.dds"))
            if value:
                for k in entries:
                    if k[0]=="pressstart" and k[1].startswith("press_start"):
                        chosen[k]=value
        elif self.lang=="ja" and not self.east:
            chosen={k:v for k,v in chosen.items() if k[0]!="pressstart"}
        ref=[]
        if self.eastern and self.west and key.startswith("__Comp__/Stage") and key.endswith("_Res.sdat"):
            reference=self.donor(self.west,overlay.sibling(key,self.west))
            ref=[overlay.unpack(r) for (g,n),r in self.sources(reference).items()
                 if n.endswith("_desc_model_us.dat")]
        edits={}
        for k,record in entries.items():
            g,n=k
            source=chosen.get(k)
            if source is None or record[128:]==source[128:]:
                continue
            if n.endswith(".dds"):
                # Never substitute a differently sized atlas or texture.
                if not overlay.compatible(record,source):
                    self.fallbacks.add(k)
                    continue
            if "_desc_model_" in n and self.eastern and self.west:
                raw=overlay.unpack(record)
                merged=overlay.item_names(raw,[overlay.unpack(source),*ref])
                if raw!=merged:
                    edits[k]=overlay.encode(record,merged)
                continue
            if key==INDEX and self.eastern and self.west:
                if n.startswith("result"):
                    # The 54 shared rows are followed by 21 western-only rows.
                    lines=overlay.unpack(source).splitlines(keepends=True)
                    if len(lines)!=75 or len(overlay.unpack(record).splitlines())!=54:
                        raise ValueError("Unexpected result table.")
                    edits[k]=overlay.encode(record,b"".join(lines[:54]))
                    continue
                if n.startswith("networds"):
                    # Different network dialog layout in the two engines.
                    self.fallbacks.add(k)
                    continue
            edits[k]=record[:128]+source[128:]
        return edits

    def apply(self,key,blob):
        rows=[(pair(g,n),a,b) for g,n,a,b in records(blob)]
        entries={k:blob[a:b] for k,a,b in rows}
        visuals=self.texture_source and key.endswith(("_Tex.sdat","_Geom.sdat","_Mat.sdat"))
        donor=self.donor(self.texture_source,key) if visuals and (
            key.endswith("_Tex.sdat") or any(overlay.art_slot(*k) for k in entries)) else {}
        if key.endswith("_Snd.sdat"):
            # A stage can be a single pack in one region and two in another.
            # Resolve the local clips by scene and name. Never replace the
            # whole bank or redirect game events, voices or timing tables.
            sounds=self.donor(self.sound_source,key) if self.sound_source!=self.base else {}
            sibling=overlay.sibling(key,self.sound_source)
            if sibling and self.sound_source!=self.base and not entries.keys()<=sounds.keys():
                sounds={**self.donor(self.sound_source,sibling),**sounds}
            edits=overlay.sound_edits(entries,sounds)
        else:
            edits=self.text(key,entries,donor)
        if visuals:
            sibling=overlay.sibling(key,self.texture_source)
            for k,r in entries.items():
                if not overlay.art_slot(*k) or k in edits:
                    continue
                other=donor.get(k) or self.shared_art.get(k)
                if not other and sibling:
                    if sibling not in self.siblings:
                        source=self.donor(self.texture_source,sibling)
                        self.siblings[sibling]={z:v for z,v in source.items() if overlay.art_slot(*z)}
                    other=self.siblings[sibling].get(k)
                if other and other[128:]!=r[128:]:
                    if overlay.art_compatible(k[1],r,other):
                        edits[k]=r[:128]+other[128:]
                        self.art_count+=1
                    else:
                        self.fallbacks.add(k)
        if key==TITLE and self.eastern and (self.graft or self.art in MODELS):
            west=self.donor(self.west,key) if self.graft else {}
            for k,r in entries.items():
                name=k[1]
                if name==overlay.SERIES:
                    table=overlay.unpack(r)
                    updated=overlay.route_title(table,self.art,MODELS,WEST,
                                                overlay.unpack(west[k]) if west else None)
                    if updated!=table:
                        edits[k]=overlay.encode(r,updated)
                elif west and name in ("title_relay_node.dat","title_state_model.dat","title_state_node2.dat"):
                    updated=overlay.western_table(name,overlay.unpack(r),overlay.unpack(west[k]))
                    edits[k]=overlay.encode(r,updated)
        elif key==TITLE and not self.eastern and self.art in MODELS:
            updated=bytearray(blob)
            adapt(updated,key,self.art,"en")
            for k,a,b in rows:
                if k[1]==overlay.SERIES:
                    edits[k]=bytes(updated[a:b])
        replace_group=self.graft and key in overlay.GROUPS
        if not edits and not replace_group:
            return blob,0
        out=bytearray(blob[:16])
        inserted=removed=0
        for k,a,b in rows:
            if replace_group and k[0]=="title_asia":
                if not inserted:
                    source=donor or self.donor(self.west,key)
                    for (group,name),record in source.items():
                        if group=="oubei_title":
                            out.extend(record)
                            inserted+=1
                removed+=1
                continue
            out.extend(edits[k] if k in edits else memoryview(blob)[a:b])
        if replace_group:
            if inserted!=overlay.GROUPS[key] or removed!=(4 if key.endswith("_Tex.sdat") else inserted):
                raise ValueError("Incomplete title graphics set.")
            struct.pack_into("<I",out,0,len(rows)+inserted-removed)
        return out,len(edits)+inserted


def pair(g,n):
    return g.decode("ascii","replace").lower(),n.decode("ascii","replace").lower()


def prepare(root, base, art, lang):
    if base not in regions.PROFILES or art not in game_input.EDITION_INFO or lang not in LANGUAGES:
        raise ValueError("Unknown regional variant or UI language.")
    if art!=base and not game_input.has_art(root,art):
        raise ValueError("Add the selected regional variant in Assets first.")
    original=root/"original"/base
    if not (original/"USRDIR/EBOOT.elf").is_file():
        raise ValueError("Missing the verified game files. Run setup again.")
    available=[t for t in regions.PROFILES if t==base or
               all((root/"original"/t/overlay.DATA/k).is_file() for k in regions.PACKS[t])]
    local=root/".local"/base
    manifest=game_input.DATA if base in overlay.WESTERN else regions.PACKS[base]
    game=local/"run/dev_hdd0/game"/base
    runtime=game.resolve()
    if not runtime.is_relative_to(root.resolve()/".local") or runtime.is_relative_to((root/"original").resolve()):
        raise ValueError("Invalid game runtime directory.")
    stamp=local/("presentation-"+base+".json")
    version=hashlib.sha256(b"".join(Path(m).read_bytes() for m in
        [__file__,game_input.__file__,overlay.__file__,*(regions.ROOT/regions.RELEASES[t]["pack"] for t in available)])).hexdigest()
    choice=[base,art,lang,version,available]
    try:
        last=json.loads(stamp.read_text(encoding="utf8"))
    except (ValueError,OSError):
        last={}
    previous=last.get("choice") if isinstance(last,dict) else None
    if not (isinstance(previous,list) and len(previous)==len(choice) and previous[3:]==choice[3:]
            and previous[0]==base and isinstance(last.get("changed"),dict)):
        last={}
    data=overlay.DATA
    metadata=("PARAM.SFO","ICON0.PNG","USRDIR/EBOOT.elf")
    if last and previous==choice and all((game/key).is_file() for key in metadata) and all(
            (game/data/key).is_file() for key in manifest):
        return
    mixer=Mixer(root,base,art,lang,available)
    prior=last.get("changed",{})
    stamp.unlink(missing_ok=True)
    changed={}
    visuals_changed={}
    omissions={}
    for key in manifest:
        src=original/data/key
        dst=game/data/key
        if not dst.resolve().is_relative_to(runtime):
            raise ValueError("Invalid data destination.")
        title=key==TITLE or key in overlay.GROUPS
        ui=key.endswith(("_Tex.sdat","_Res.sdat")) or key==INDEX
        visuals=key.endswith(("_Tex.sdat","_Geom.sdat","_Mat.sdat"))
        sound=key.endswith("_Snd.sdat")
        # Identical banks need no extra I/O. A language-only change never
        # touches a sound bank, even if other artwork is installed.
        swap_sound=sound and regions.PACKS[mixer.sound_source].get(key)!=manifest[key]
        affected=title or swap_sound or key in prior or (ui and not mixer.native) or (visuals and mixer.texture_source)
        if last and dst.is_file():
            if not affected and key not in prior:
                continue
            if (sound and last.get("audio")==mixer.sound_source) or (
                    not sound and previous[2]==lang and not title and
                    not (visuals and previous[1].split("-",1)[0]!=art.split("-",1)[0] and
                         (mixer.texture_source or previous[1].split("-",1)[0] in available and previous[1]!=base)) and
                    not (lang in ("fr","es") and key=="__Comp__/Menu_Tex.sdat")):
                if key in prior:
                    changed[key]=prior[key]
                if key in last.get("visuals",{}):
                    visuals_changed[key]=last["visuals"][key]
                if key in last.get("omissions",{}):
                    omissions[key]=last["omissions"][key]
                continue
        blob=overlay.read_verified(original,key,manifest)
        updates=0
        if affected:
            mixer.art_count=0
            mixer.fallbacks.clear()
            blob,updates=mixer.apply(key,blob)
            if mixer.art_count:
                visuals_changed[key]=mixer.art_count
            if mixer.fallbacks:
                omissions[key]=sorted(mixer.fallbacks)
        if updates:
            changed[key]=updates
        if updates or key in prior or not last or not dst.is_file():
            install_file(dst,src,blob)
    for key in metadata:
        if last and (game/key).is_file():
            continue
        if not (game/key).resolve().is_relative_to(runtime):
            raise ValueError("Invalid game destination.")
        install_file(game/key,original/key)
    state=dict(choice=choice,changed=changed,records=sum(changed.values()),audio=mixer.sound_source,
               visuals=visuals_changed,omissions=omissions,
               fallbacks=sorted({tuple(k) for values in omissions.values() for k in values}),
               western_title=bool(mixer.graft))
    install_file(stamp,None,json.dumps(state).encode())


if __name__=="__main__":
    import sys
    try:
        root=Path(__file__).absolute().parents[1]
        base,art,lang=sys.argv[1:]
        if base not in regions.PROFILES:
            raise ValueError("Unknown native build profile.")
        expected=regions.RELEASES[base]["elf"][1]
        if game_input.toolchain.sha(root/"original"/base/"USRDIR/EBOOT.elf")!=expected:
            raise ValueError("The installed executable changed. Run setup again.")
        prepare(root,base,art,lang)
        if game_input.toolchain.sha(root/".local"/base/"run/dev_hdd0/game"/base/"USRDIR/EBOOT.elf")!=expected:
            raise ValueError("Unexpected runtime executable. Run setup again.")
    except Exception as exc:
        sys.exit("Game assets: "+str(exc))
