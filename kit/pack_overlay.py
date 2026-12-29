"""Private, verified resource overlays. Never load code from a donor."""
from pathlib import Path
from functools import lru_cache
import hashlib
import re
import struct
import zlib

import regions

WESTERN = (regions.US, regions.EU)
EASTERN = (regions.JP, regions.ASIA)
DATA = Path("USRDIR/DATA_PACK")
COMMON = "__Comp__/CommonTexture_Tex.sdat"
SERIES = "title_relay_series.dat"
OLD = b"TITLE_ASIA"
NEW = b"OUBEI_TITLE"
GROUPS = {f"__Comp__/Title_{name}.sdat": count for name, count in
          (("Geom",5),("Mat",5),("Model",1),("Tex",7))}


def read_verified(folder,key,profile):
    path=folder/DATA/key
    size,digest=profile[key]
    blob=path.read_bytes()
    if len(blob)!=size or hashlib.sha256(blob).hexdigest()!=digest:
        raise ValueError("Game data changed. Run setup again for "+folder.name+"/"+key)
    return blob


def unpack(record):
    kind,size,stored=struct.unpack_from("<III",record,128)
    data=record[144:]
    if not kind and len(data)==size:
        return data
    magic,ver,count,raw,total=struct.unpack_from(">4sHHII",data)
    if (magic,ver,raw,total)!=(b"segs",5,size,stored) or len(data)!=total:
        raise ValueError("Invalid local resource header.")
    output=bytearray()
    for i in range(count):
        n,w,p=struct.unpack_from(">HHI",data,16+8*i)
        chunk=data[p&~1:(p&~1)+(n or 65536)]
        block=zlib.decompress(chunk,-15) if p&1 else chunk
        if len(block)!=(w or 65536):
            raise ValueError("Invalid local resource block.")
        output.extend(block)
    if len(output)!=size:
        raise ValueError("Incomplete local resource.")
    return bytes(output)


def encode(record,data):
    header=bytearray(record[:144])
    kind,=struct.unpack_from("<I",header,128)
    if not kind:
        struct.pack_into("<II",header,132,len(data),0)
        return bytes(header)+data
    count=(len(data)+65535)//65536
    body=bytearray((16+8*count+15)&~15)
    for i in range(count):
        block=data[i*65536:(i+1)*65536]
        compressed=zlib.compress(block,9,wbits=-15)
        use=len(compressed)<len(block)
        part=compressed if use else block
        struct.pack_into(">HHI",body,16+i*8,len(part)&65535,len(block)&65535,len(body)+use)
        body.extend(part)
        body.extend(bytes(-len(body)%16))
    struct.pack_into(">4sHHII",body,0,b"segs",5,count,len(data),len(body))
    struct.pack_into("<II",header,132,len(data),len(body))
    return bytes(header+body)


def fixed_rows(data,width):
    n,=struct.unpack_from(">I",data)
    if len(data)!=4+n*width:
        raise ValueError("Incompatible resource table.")
    return [data[i:i+width] for i in range(4,len(data),width)]


def western_table(name,table,source):
    """Replace the unused Asian display model and its matching node records."""
    if name=="title_relay_node.dat":
        def rows(b):
            lines=b.split(b"\r\n")
            if len(lines)!=int(lines[0])*6+2 or lines[-1]:
                raise ValueError("Incompatible title node list.")
            return [lines[i:i+6] for i in range(1,len(lines)-1,6)]
        def group(row):
            return row[0]
        def write(items):
            return str(len(items)).encode()+b"\r\n"+b"".join(b"\r\n".join(x)+b"\r\n" for x in items)
    else:
        width={"title_state_node2.dat":624, "title_state_model.dat":152}[name]
        def rows(b):
            return fixed_rows(b,width)
        def group(row):
            return row[:32].rstrip(b"\0")
        def write(items):
            return struct.pack(">I",len(items))+b"".join(items)
    target=rows(table)
    indexes=[i for i,r in enumerate(target) if group(r)==OLD]
    replacements=[r for r in rows(source) if group(r)==NEW]
    if len(indexes)!=len(replacements) or len(indexes)!=(1 if name=="title_state_model.dat" else 5):
        raise ValueError("Title model and node table do not match.")
    for i,r in zip(indexes,replacements):
        target[i]=r
    return write(target)


def route_title(table,selected,models,west,western_source=None):
    # Only redirect the zero-damage display models. All gameplay series retain
    # their own model, break and damage links. Asian players can request any
    # of four aliases depending on the language saved by the guest.
    lines=table.split(b"\r\n")
    def lookup(key,parts):
        if parts.count(key)!=1:
            raise ValueError("Missing title resource.")
        i=parts.index(key)
        if parts[i+3]!=b"0":
            raise ValueError("Unexpected title resource type.")
        return i
    if western_source:
        donor=western_source.split(b"\r\n")
        a=lookup(west,donor)
        b=lookup(b"TITLE_ASIA_TITLE_ASIA",lines)
        lines[b:b+3]=donor[a:a+3]
    key=models.get(selected,west)
    i=lookup(key,lines)
    body=lines[i+1:i+3]
    for alias in models.values():
        j=lookup(alias,lines)
        lines[j+1:j+3]=body
    return b"\r\n".join(lines)


def item_names(original,translations):
    """Retain local object keys, ordering and count, including stage variants."""
    rows=fixed_rows(original,192)
    names={}
    for data in translations:
        for row in fixed_rows(data,192):
            names.setdefault(row[:64],row[64:])
    return original[:4]+b"".join(r[:64]+names.get(r[:64],r[64:]) for r in rows)


def variants(group,name,language,art,localize):
    """Map the aliases for one menu or HUD resource to the requested source."""
    if group.startswith(("kidou","eula")) or name.startswith("res_tex_us_"):
        return None
    if not ("_us." in name or "_us_" in name or name=="networds_en.dat" or
            (name.startswith("ss_mission") and name.endswith("_en.dds"))):
        return None
    us=(group,name)
    family={l:localize(group,name,l,art) for l in LANGS}
    family["en"]=us
    if name=="press_start_us.dds":
        family["ja"]=(group,"press_start.dds")
    if name.startswith("ss_mission"):
        family["ja"]=(group,name.replace("_en.","."))
    aliases=set(family.values())-{None}
    if name=="press_start_us.dds":
        aliases.update((group,"press_start_"+c+".dds") for c in ("us_fr","us_sp","fr","sp"))
    east=None
    if group=="manual_us":
        east=("manual_ae",name.replace("manual_us_","manual_ae_"))
    elif name.endswith("_desc_model_us.dat"):
        east=(group,name[:-6]+"english.dat")
    elif name in ("ma_us.dds","boss_info_us.dds"):
        east=(group,name.replace("_us.","_ae."))
    elif name.startswith("res_tex_") and name.endswith("_us.dds"):
        east=(group,"res_tex_us_"+name[8:-7]+".dds")
    elif name=="result_us.dat" or name.startswith("mission") and name.endswith(".dat"):
        east=(group,name.replace("_us","_en"))
    if east:
        aliases.add(east)
    want=family.get(language)
    options=[want]
    if language=="en":
        options.append(east)
    if name=="networds_en.dat" and language=="en":
        options=[us]
    return aliases, [v for v in options if v]


LANGS=("en","en-gb","ja","fr","de","it","es","nl","pt","ko","zh-t","ru","fi","sv","da","no")


def native_keys(group,name):
    """Reconstruct a family when only a Japanese or Asian copy is present."""
    if group=="manual_jp":
        return "manual_us",name.replace("manual_jp_","manual_us_")
    if name.endswith("_desc_model_japan.dat"):
        return group,name[:-9]+"us.dat"
    if name=="result.dat" or re.fullmatch(r"mission[123]_(words|title)\.dat",name):
        return group,name.replace("result.","result_us.").replace("_words","_us_words").replace("_title","_us_title")
    if name=="networds_en.dat":
        return group,name
    if name in ("ma.dds","boss_info.dds") or re.fullmatch(r"res_tex_\d\d\.dds",name):
        return group,name[:-4]+"_us.dds"
    if re.fullmatch(r"ss_mission\d\d\.dds",name):
        return group,name[:-4]+"_en.dds"
    return None


# The titles share these art slots. Never use a region's object definitions,
# collision shapes, menu event lists or level scripting as a visual override.
ART_GROUPS={"ending_pic","stageresult","stagevs","beer","bike","tabaco",
            "hanger","fireextinguisher","superball","uchusenkan",
            "title_haikei","title_hangle","title_hantai","title_asiaeigo"}


GEOMETRY={"tabaco","bike","uchusenkan","uchustation02","sa_yomeikobayashi","fireextinguisher"}


def art_slot(group,name):
    if name.endswith(".geom.edge"):
        return group in GEOMETRY
    if name.endswith(".mat.edge"):
        return group=="tabaco"
    if not name.endswith(".dds"):
        return False
    return (group in ART_GROUPS or (group=="stageselectmap" and name=="stageselectmap_tex.dds")
            or (group=="res_tex_s_ui" and name=="info_gomi3.dds")
            or (group=="res_tex_s_icon" and re.fullmatch(r"(fire|rot|smash|score)_\d+\.dds",name)))


@lru_cache(maxsize=4096)
def dimensions(prefix):
    # Only the start of the first block is needed. Some editions contain
    # additional mip levels or a different supported DXT compression.
    if prefix[144:148]==b"segs":
        cl,_,pos=struct.unpack_from(">HHI",prefix,160)
        p=144+(pos&~1)
        raw=prefix[p:p+(cl or 65536)]
        header=zlib.decompressobj(-15).decompress(raw,128) if pos&1 else raw
    else:
        header=prefix[144:]
    if len(header)<128 or header[:4]!=b"DDS ":
        raise ValueError("Expected a readable UI texture.")
    return struct.unpack_from("<II",header,12)


def texture_size(record):
    if record[144:148]!=b"segs":
        return dimensions(record[:272])
    n,_,p=struct.unpack_from(">HHI",record,160)
    return dimensions(record[:144+(p&~1)+(n or 65536)])


def compatible(a,b):
    return texture_size(a)==texture_size(b)



def sibling(key,donor):
    # The western Ref packs centralize shared objects. Eastern stages
    # repeat those slots in the normal, training and hard layouts.
    name=Path(key).stem
    if not re.fullmatch(r"Stage[1-6](?:_\w+)?_(Tex|Geom|Mat|Res|Snd)",name):
        return None
    stage,kind=name.split("_")[0],name.split("_")[-1]
    variant="_Ref" if donor in WESTERN else "_eco" if stage=="Stage6" else ""
    result=f"__Comp__/{stage}{variant}_{kind}.sdat"
    if result!=key:
        return result
    return None


def sound_edits(slots,donor):
    """Keep each native slot, its order, timing and MSF stream description."""
    changes={}
    for key,record in slots.items():
        source=donor.get(key)
        # These retail sound archives contain uncompressed MSF records.
        # Require the same size, encoding and complete 64-byte MSF header.
        # Missing cues (e.g. a title prop) must retain their original clip.
        if (source is None or len(record)!=len(source) or len(record)<208
                or not key[1].endswith(".msf") or record[128:132]!=bytes(4)
                or record[144:148]!=b"MSFC" or record[128:208]!=source[128:208]):
            continue
        if record!=source and memoryview(record)[208:]!=memoryview(source)[208:]:
            changes[key]=record[:208]+source[208:]
    return changes


def art_compatible(name,a,b):
    if not name.endswith(".dds"):
        return True
    h,w=texture_size(a)
    y,x=texture_size(b)
    # The reviewed object UVs are normalized. Different native mip counts
    # and dimensions are intentional. Never extend this rule to UI atlases.
    return h>0 and w>0 and y>0 and x>0 and w*y==x*h
