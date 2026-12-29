"""Small synthetic resource tables. No game, toolchain or display required."""
import os
from pathlib import Path
import struct
import unittest
from unittest.mock import patch

import game_input
import pack_overlay as o
import presentation as p
import regions


def record(value,kind=1):
    return o.encode(struct.pack("<64s64sIII4x",b"group",b"file",kind,0,0),value)


def table(*rows):
    return struct.pack(">I",len(rows))+b"".join(rows)


class PackOverlayTest(unittest.TestCase):
    def test_records(self):
        for data in (b"example",bytes(65536),os.urandom(65536)+b"x"*71350):
            for kind in (0,1):
                with self.subTest(length=len(data),kind=kind):
                    item=record(data,kind)
                    self.assertEqual(o.unpack(item),data)
                    self.assertEqual(len(list(p.records(struct.pack("<I12x",1)+item))),1)
                    if kind:
                        self.assertEqual(len(item)%16,0)

    def test_bad_layout(self):
        with self.assertRaises(ValueError):
            o.fixed_rows(table(b"too short"),192)
        with self.assertRaises(ValueError):
            o.unpack(record(b"hello")[:-1])
        with self.assertRaises(ValueError):
            o.western_table("title_state_model.dat",table(),table())

    def test_sound_requires_compatible_local_slot(self):
        def clip(payload,version=b"1"):
            return o.encode(struct.pack("<64s64sIII4x",b"group",b"clip.msf",0,0,0),
                            b"MSFC"+version+bytes(59)+payload)
        key=("group","clip.msf")
        base=clip(b"old!")
        replacement=clip(b"new!")
        for bank in ({},{key:base},{("different",key[1]):replacement},
                     {key:clip(b"new!",b"2")},{key:clip(b"too long")},{key:b"bad"}):
            self.assertEqual(o.sound_edits({key:base},bank),{})
        self.assertEqual(o.sound_edits({key:base},{key:replacement}),{key:replacement})
        def donor(title,name):
            self.assertEqual(title,regions.JP)
            return {key:replacement} if name=="__Comp__/Stage5_Snd.sdat" else {}
        # Initialization also looks for shared title art. Keep the entire
        # resource lookup synthetic, including the constructor.
        with patch.object(p.Mixer,"donor",side_effect=donor):
            mixer=p.Mixer(Path("."),regions.US,regions.JP,"en",[regions.US,regions.JP])
            prefix=struct.pack("<I12x",2)+record(b"untouched",0)
            self.assertEqual(mixer.apply("__Comp__/Stage5_Ref_Snd.sdat",prefix+base),(prefix+replacement,1))
        self.assertEqual(o.sibling("__Comp__/Stage6_Ref_Snd.sdat",regions.JP),
                         "__Comp__/Stage6_eco_Snd.sdat")
        self.assertEqual(p.Mixer(Path("."),regions.US,regions.JP,"en",[regions.US]).sound_source,regions.US)

    def test_local_item_identity(self):
        def row(k,label):
            return struct.pack("64s128s",k,label)
        a,b,c=row(b"a",b"one"),row(b"b",b"two"),row(b"c",b"three")
        updated=o.item_names(table(a,b,c),[table(row(b"b",b"B"),row(b"d",b"D")),
                                         table(row(b"b",b"alt"),row(b"a",b"A"))])
        self.assertEqual(updated,table(row(b"a",b"A"),row(b"b",b"B"),c))

    def test_display_model(self):
        def series(*groups):
            rows=[str(len(groups)).encode()]
            for i,key in enumerate(groups):
                rows.extend((key,b"model"+str(i).encode(),b"file",b"0"))
            return b"\r\n".join(rows)
        local=series(b"TITLE_ASIA_TITLE_ASIA",*p.MODELS.values(),b"ordinary")
        west=series(p.WEST)
        for edition in game_input.EDITION_INFO:
            source=None if edition in p.MODELS else west
            out=o.route_title(local,edition,p.MODELS,p.WEST,source).splitlines()
            value=out[out.index(p.MODELS.get(edition,p.WEST))+1]
            for alias in p.MODELS.values():
                self.assertEqual(out[out.index(alias)+1],value)
            self.assertEqual(out[-4:],local.splitlines()[-4:])

    def test_no_western_copy(self):
        for title in o.EASTERN:
            with self.assertRaisesRegex(ValueError,"US or European"):
                p.Mixer(Path("."),title,title,"de",[title])
            for lang,stem in (("en","english"),("ja","japan"),("ko","hangul"),("zh-t","chaina")):
                mixer=p.Mixer(Path("."),title,title,lang,[title])
                slots={("table","level_desc_model_"+s+".dat"):s for s in ("english","japan","hangul","chaina")}
                self.assertEqual(set(mixer.sources(slots).values()),{stem})

    def test_art_is_not_physics(self):
        self.assertEqual(o.sibling("__Comp__/Stage3_Hell_Geom.sdat",regions.US),
                         "__Comp__/Stage3_Ref_Geom.sdat")
        self.assertEqual(o.sibling("__Comp__/Stage6_Ref_Tex.sdat",regions.JP),
                         "__Comp__/Stage6_eco_Tex.sdat")
        self.assertTrue(o.art_slot("bike","part.geom.edge"))
        for name in ("part.hkx","collision.dat","stage.sdat","audio.bin"):
            self.assertFalse(o.art_slot("bike",name))
        self.assertFalse(o.art_slot("menu_ui","accept.dds"))

    def test_language_and_art_are_independent(self):
        self.assertEqual(set(p.LANGUAGES),set(o.LANGS))
        for title in regions.PROFILES:
            for art in game_input.EDITION_INFO:
                for lang in p.LANGUAGES:
                    us=("menu_ui","accept_us.dds")
                    family,want=o.variants(*us,lang,art,p.localized)
                    slot=us if title==regions.US else ("menu_ui",
                        "accept_uk.dds" if title==regions.EU else "accept.dds")
                    self.assertIn(slot,family)
                    self.assertEqual(want[0],p.localized(*us,lang,art))
                    mixer=p.Mixer.__new__(p.Mixer)
                    mixer.base=title
                    mixer.west=regions.US
                    mixer.lang=lang
                    mixer.art=art
                    self.assertEqual(mixer.sources({k:k for k in family})[slot],want[0])
                    self.assertIsNone(o.variants("eula","eula_us_01.dds",lang,art,p.localized))

    def test_eastern_profiles(self):
        for title in o.EASTERN:
            layout=regions.Layout(title)
            job=next(int(ea,16) for k,ea in layout.jobs.items() if k.endswith("_14288.bin"))
            text=layout.apply("water_list.h",(regions.ROOT.parent/"src/water_list.h").read_bytes())
            self.assertIn(hex(job+0x10000).encode(),text)
            self.assertIn(b"0x037d0008",text)
            self.assertIn(b"304359539",text)
            for name in ("practice.cmake","voice_defer.h"):
                text=layout.apply(name,(regions.ROOT.parent/"src"/name).read_bytes())
                for stale in (b"0x951DB4",b"0x734,",b"0x7D0)",b"0x12a4",b"0x12c0"):
                    self.assertNotIn(stale,text)


if __name__=="__main__":
    unittest.main()
