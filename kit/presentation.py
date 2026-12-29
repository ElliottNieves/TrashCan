"""Resolve a title model and UI language inside a verified local retail data set.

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
        raise ValueError("Selected title model is missing from this edition.")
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


# The European executable has a language picker. Swapping US and French
# keys there would turn the native French menu back into US English.
def text_override(base,lang):
    if base==regions.US:
        return lang
    return "en"

def prepare(root, base, art, lang):
    if base not in regions.PROFILES or art not in game_input.EDITION_INFO or lang not in LANGUAGES:
        raise ValueError("Unknown game edition or UI language.")
    if art != base and not game_input.has_art(root,art):
        raise ValueError("Add the selected game edition in Assets first.")
    original = root/"original"/base
    assets = root/"original"/art.split("-",1)[0]
    if (not (assets/"USRDIR/EBOOT.elf").is_file() or
            regions.RELEASES[base]["pack"]!=regions.RELEASES[assets.name]["pack"]):
        assets = original
    western=base in (regions.US,regions.EU)
    override=text_override(base,lang)
    local = root/".local"/base
    manifest=game_input.DATA if western else regions.PACKS[base]
    game = local/"run/dev_hdd0/game"/base
    runtime = game.resolve()
    if not runtime.is_relative_to(root.resolve()/".local") or runtime.is_relative_to((root/"original").resolve()):
        raise ValueError("Invalid game runtime directory.")
    if not (original/"USRDIR/EBOOT.elf").is_file():
        raise ValueError("Missing the verified game files. Run setup again.")
    stamp = local/("presentation-"+base+".json")
    version = hashlib.sha256(Path(__file__).read_bytes()+Path(game_input.__file__).read_bytes()+
                             (regions.ROOT/regions.RELEASES[base]["pack"]).read_bytes()).hexdigest()
    choice = [base,art,lang,version,assets.name]
    last = {}
    if stamp.is_file():
        try:
            last = json.loads(stamp.read_text(encoding="utf8"))
        except (ValueError, OSError):
            pass
    data = Path("USRDIR/DATA_PACK")
    previous = last.get("choice") if isinstance(last,dict) else None
    if not (isinstance(previous,list) and len(previous)==len(choice) and previous[3:]==choice[3:]
            and previous[0]==base and isinstance(last.get("changed"),dict)):
        last={}
    prior=last.get("changed",{})
    metadata=("PARAM.SFO","ICON0.PNG","USRDIR/EBOOT.elf")
    if last and previous==choice and all((game/key).is_file() for key in metadata) and all(
            (game/data/key).is_file() for key in manifest):
        return
    # Publish the new stamp last. An interrupted update leaves no stamp and
    # is rebuilt from the clean import on the next start.
    stamp.unlink(missing_ok=True)
    changed={}
    same_text=last and previous[2]==lang
    for key, (size,digest) in manifest.items():
        # The build ID, executable, save template and game metadata stay
        # together. Select only data files from a second complete installation.
        src = (assets if key.startswith("__Comp__/") else original)/data/key
        dst = game/data/key
        change_card=(same_text and lang in ("fr","es") and (art==game_input.US)!=(previous[1]==game_input.US)
                     and key in ("__Comp__/Title_Tex.sdat","__Comp__/Menu_Tex.sdat"))
        if same_text and key!=TITLE and not change_card and dst.is_file():
            # Retain the other translated packs and their restoration list
            # when only the regional title changes.
            if key in prior:
                changed[key]=prior[key]
            continue
        if not dst.resolve().is_relative_to(runtime):
            raise ValueError("Invalid data destination.")
        needs_text = override!="en" and (key.endswith(("_Tex.sdat","_Res.sdat")) or key==INDEX)
        needs_model = western and key==TITLE and art in MODELS
        if not (needs_text or needs_model or key in prior or not last) and dst.is_file():
            continue
        if src.stat().st_size!=size:
            raise ValueError("Changed game file. Run setup again for "+key)
        blob=bytearray(src.read_bytes())
        if hashlib.sha256(blob).hexdigest()!=digest:
            raise ValueError("Game data no longer matches the installed profile: "+key)
        updates=adapt(blob,key,art,override) if needs_text or needs_model else 0
        if updates:
            changed[key]=updates
        if updates or key in prior or not last or not dst.is_file():
            install_file(dst,src,blob)
    for key in metadata:
        if last and (game/key).is_file():
            continue
        if not (game/key).resolve().is_relative_to(runtime):
            raise ValueError("Invalid game destination.")
        install_file(game/key, original/key)
    state=dict(choice=choice,changed=changed,records=sum(changed.values()))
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
