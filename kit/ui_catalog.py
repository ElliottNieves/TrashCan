"""Choose UI textures by group and name. Compute the player's exact guest-byte key."""
import hashlib
import re
import struct

# Match both the archive group and the complete texture stem. In particular,
# exclude materials on playable objects, normal maps, black layers, lines,
# debris, effects and mutable surfaces.
RULES = {
    "OUBEI_TITLE": ("title", r"Title_HAIKEI01|TMsan|oubei_mozi"),
    "KIDOU_LOGO": ("splash", r"KIDOU_(?:LOGO_(?:00|00_EN|01_us|02|03|04)|TENKAN_us)"),
    "KIDOU_AGS_E": ("splash", r"KIDOU_US_0[123]"),
    "RES_TEX_S_TITLE": ("splash", r"kiyaku|kiyaku_point|RINRI_EN"),
    "PressStart": ("title", r"PRESS_START_us"),
    # Tuika contains the wrench and question mark cards for settings/help.
    "StageSelectMap": ("menu", r"(?:ma|mi|vs|st[1-5])_us|Tuika_tex"),
    "Manual_us": ("manual", r"Manual_us_[01]\d"),
    "RANKING": ("ranking", r"(?:ENDRESS|HELL|MAINDISH|TRANING)_(?:TOTAL|WEEK)_RANKING|RANKING_\w+"),
    "Menu_UI": ("menu", r"\w+_us|(?:BATU|MARU|SIKAKU|SANKAKU)_BUTTON|PauseMenuIcon|"
                r"MissionUI|SS_mission0[123]_(?:EN|ww)"),
    "RES_TEX_S_UI": ("menu", r"\w+_us|PauseMenuIcon|SIKAKU_BUTTON|info_gomi3|info_name|name_[123]"),
    "UI": ("hud", r"head|icon(?:_\d\d)?|info(?:_gomi3|_name)?|number|score_(?:\d\d|font|x)"),
    "RES_MDL_S_UI": ("hud", r"head|icon(?:_00)?|info|number|score_(?:00|font|x)|Outlamp|"
                     r"(?:next|hold|tmp)_us|next_vs0?|hold_vs|next_right"),
    "ICON": ("hud", r"(?:Fire|Smash)_\d|Mottainai(?:_bad)?|Warning"),
    "RES_TEX_S_ICON": ("hud", r"\w+_us|(?:Boss|Burst|Fire|Rot|Smash)_\d|BurstChain|"
                       r"icon_\d\d|score_\d\d|Mottainai(?:_bad)?|Warning|vs_(?:star|bigstar)|"
                       r"Penalty(?:_babo)?|Yajirushi"),
    "RES_TEX_S_SMSK": ("menu", r"Kanban_tex_0[123]_us|Res_tex_(?:US_0[0-7]|0[0-7]_us)"),
    "Rank_ww_Tex": ("results", r"Rank_(?:S{1,3}|[A-E])_us"),
    "Result_numbers": ("results", r"\d|kg|kanma"),
    "RESULT": ("results", r"\d\d|(?:BIG_|Small_|SMALL_)?RANK(?:_[A-ES]+)?|Co2|Colon|Comma|"
               r"ECO_Point|EGO_Point|EGOECO|Small_Liter|SMALL_P|Yen|Environment_deterioration|"
               r"Money_of_processed_garbage"),
    "Pause": ("menu", r"PAUSE_tex"),
    "GAMEOVER_OS": ("results", r"GAMEOVER_us"),
    "CLEARCLEAN_OS": ("results", r"CLEARCLEAN_us"),
    "ENDING": ("results", r"GOLD_GOMIBAKO_CLEAR_us|TOTAL_RESULT|TRAINING_CLEAR"),
}
RULES["RES_TEX_S_RESULT"] = RULES["RESULT"]


EXTRA = {
    "RES_TEX_S_UI": ("menu", r"StaffRoll_[12](?:_scea)?|GENGO_SENTAKU"),
    "RES_TEX_S_RESULT": ("results", r"STAGE\dResult|Result_Blue_bar"),
    "RESULT": ("results", r"STAGE\dResult|Result_Blue_bar"),
    "ENDING": ("results", r"BAD_ENDING"),
    "ENDING_PIC": ("ending", r"ENDING_(?:[1-9]|1[01])"),
    "RES_TEX_S_ICON": ("hud", r"mission_start|vs_2push"),
    "RES_MDL_S_UI": ("hud", r"mission_start"),
    "KIDOU_LOGO": ("splash", r"KIDOU_LOGO_01"),
}

# Preserve artwork embedded on mixed 3D sheets. The contour filter is for
# flat display art, especially full-size manuals and result screens.
_mixed=re.compile(
    r"title/oubei_mozi|hud/(?:head|icon(?:_\d+)?|info|Outlamp|(?:hold|next)_vs0?)|"
    r"menu/(?:(?:ma|mi|st\d|vs)_\w\w|Tuika_tex|Kanban_tex_.*|Res_tex_.*|name_\d)|"
    r"results/(?:RANK|EGOECO|Rank_.*_\w\w)")


def recipe(label,w,h):
    if _mixed.fullmatch(label):
        return ("sharp",4 if max(w,h)<=256 else 2)
    if h>1024 or (w*h>512*512 and label.startswith(("hud/","title/"))):
        return ("display",2)
    return ("display",4)


def renderer_key(dds, *, credits=False):
    """Mirror artpack.inc's TPA1 key for stock RSX DXT textures only."""
    if dds[:4] != b"DDS " or struct.unpack_from("<I", dds, 4)[0] != 124:
        raise ValueError("bad DDS header")
    h, w = struct.unpack_from("<II", dds, 12)
    mips = struct.unpack_from("<I", dds, 28)[0] or 1
    fmt = {b"DXT1": 0x86, b"DXT3": 0x87, b"DXT5": 0x88}.get(bytes(dds[84:88]))
    tall_strip = credits and w == 512 and h == 4096 and fmt == 0x87
    if not fmt or min(w, h) < 4 or (max(w, h) > 2048 and not tall_strip) or (w | h) & 3 or mips > 14:
        return None
    span = sum(max(1, ((w >> level) + 3) // 4) * max(1, ((h >> level) + 3) // 4)
               for level in range(mips)) * (8 if fmt == 0x86 else 16)
    if len(dds) != 128 + span:
        raise ValueError(f"DDS mip span {len(dds)-128} disagrees with {span}")
    digest = hashlib.sha256(struct.pack("<8I", 0x31415054, w, h, fmt, 0xaae4, mips, 0, span))
    digest.update(memoryview(dds)[128:])
    return digest.hexdigest()


# The named UI groups below contain a mixture of localised labels, manual
# pages and plain overlays. Exclude in-world textures and object materials.
def classify(group,name):
    if not name.lower().endswith(".dds"):
        return
    stem=name[:-4]
    for rules in (RULES,EXTRA):
        spec=rules.get(group)
        if spec and re.fullmatch(spec[1],stem):
            return spec[0]
    g=group.lower()
    if g.startswith("manual_") and re.fullmatch(r"manual_\w\w_\d\d",stem.lower()):
        return "manual"
    if g=="pressstart" and stem.lower().startswith("press_start"):
        return "title"
    if g=="kidou_logo" and stem.lower().startswith(("kidou_logo_","kidou_tenkan")):
        return "splash"
    if g in ("title_hangle","title_hantai","title_asiaeigo","title_haikei","title_asia") and (
           stem.lower().endswith("_mozi") or stem.lower() in ("logocyan","tmsan")):
        return "title"
    if g.startswith("kidou_ags_") and stem.lower().startswith("kidou_"):
        return "splash"
    if g in ("menu_ui","res_tex_s_ui","stageselectmap","res_tex_s_smsk","res_mdl_s_ui",
              "res_tex_s_icon","rank_ww_tex","gameover_os","clearclean_os","ending"):
        alt=re.sub(r"_(uk|us|en|kr|cn|sp|it|fr|ge|du|po|ru|fi|sw|da|no|ah|ac|ae)(?=_|$)", "_us",stem,flags=re.I)
        spec=RULES.get(group)
        if spec and (re.fullmatch(spec[1],alt) or re.fullmatch(spec[1],stem+"_us")):
            return spec[0]
    if g=="menu_ui" and stem.lower().startswith("ss_mission"):
        return "menu"
    if g=="res_tex_s_smsk" and re.fullmatch(r"Res_tex_\w\w_\d\d",stem,re.I):
        return "menu"


# A source texture may be shared across languages. Keep neutral resources
# and English fallbacks, then add the selected translation's own glyphs.
LANGUAGE_CODES={"en":"us","en-gb":"uk","ja":"jp","ko":"kr","zh-t":"cn",
                "es":"sp","de":"ge","nl":"du","pt":"po","sv":"sw"}
LOCALES=set("uk us en jp fr ge it sp du po kr cn ru fi sw da no ac ae ah".split())

def active(group,name,lang):
    code=LANGUAGE_CODES.get(lang,lang)
    allowed={"us","en",code}
    if code=="kr":
        allowed.add("ah")
    if code=="cn":
        allowed.add("ac")
    if code in ("us","uk"):
        allowed.add("ae")
    tokens=set(name[:-4].lower().split("_")[1:])
    if group.lower().startswith("manual_"):
        return group[7:].lower() in allowed
    return not ((tokens&LOCALES)-allowed)


def intact(folder,ready):
    try:
        rows=ready.read_text(encoding="ascii").splitlines()
        for row in rows:
            code,_,_,size,stored=row.split("\t")
            if not re.fullmatch("[0-9a-f]{64}",code):
                return False
            w,h=map(int,size.split("x"))
            if not 16<int(stored)<=16+w*h*4 or (folder/(code+".tprgba")).stat().st_size!=int(stored):
                return False
        return bool(rows)
    except (ValueError,OSError):
        return False
