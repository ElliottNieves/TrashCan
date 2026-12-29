"""Offline checks with synthetic data. No game files or player are needed."""
from pathlib import Path
import hashlib
import json
import struct
import tempfile
import unittest
from unittest.mock import patch
import zlib
import zipfile

import game_input
import presentation as p


def pack(*items):
    result=bytearray(struct.pack("<I12x",len(items)))
    for name,value in items:
        encoded=name==p.RELAY
        result.extend(struct.pack("<64s64sIII4x",b"group",name,encoded,len(value),len(value)))
        result.extend(value)
    return result


def relay():
    lines=[p.WEST,b"example",*p.MODELS.values(),b"end"]
    content=b"\r\n".join(lines)
    compressed=zlib.compress(content,9,wbits=-15)
    buf=bytearray(512)
    struct.pack_into(">4sHHIIHHI",buf,0,b"segs",5,1,len(content),len(buf),len(compressed),len(content),33)
    buf[32:32+len(compressed)]=compressed
    return pack((p.RELAY,buf))


class PresentationTest(unittest.TestCase):
    def test_titles(self):
        for asset,model in p.MODELS.items():
            blob=relay()
            self.assertEqual(p.adapt(blob,p.TITLE,asset,"en"),1)
            self.assertEqual(len(blob),len(relay()))
            self.assertEqual(zlib.decompress(blob[192:],-15).splitlines()[0],model)
            self.assertEqual(len(list(p.records(blob))),1)

    def test_language(self):
        for lang,(suffix,desc,manual) in p.LANGUAGES.items():
            blob=pack((b"thing_desc_model_us.dat",b"original"),
                      (("thing_desc_model_"+desc+".dat").encode(),b"localized"))
            if lang=="en":
                self.assertEqual(p.adapt(blob,p.INDEX,game_input.US,lang),0)
                continue
            pristine=bytes(blob)
            self.assertEqual(p.adapt(blob,p.INDEX,game_input.US,lang),1)
            self.assertEqual(list(p.records(blob))[1][1],b"thing_desc_model_us.dat")
            p.adapt(blob,p.INDEX,game_input.US,lang)
            self.assertEqual(blob,pristine)
        self.assertIsNone(p.localized("pressstart","press_start_us.dds","ja"))
        self.assertEqual(p.localized("title","press_start_us.dds","fr")[1],"press_start_us_fr.dds")
        self.assertEqual(p.localized("title","press_start_us.dds","fr","NPEA00122")[1],"press_start_fr.dds")
        self.assertEqual(p.localized("manual_us","manual_us_01.dds","ko"),("manual_ah","manual_ah_01.dds"))
        self.assertEqual(p.localized("a","res_tex_00_us.dds","zh-t"),("a","res_tex_cn_00.dds"))
        self.assertIsNone(p.localized("a","eula_us_1.dds","fr"))

    def test_artwork_archive(self):
        with tempfile.TemporaryDirectory() as temp:
            archive=Path(temp)/"supplement.zip"
            with zipfile.ZipFile(archive,"w") as f:
                f.writestr("sample/PARAM.SFO",b"metadata")
                f.writestr("sample/ICON0.PNG",b"art")
            from discovery import Collection
            with Collection() as scan, self.assertRaisesRegex(ValueError,"recognised"):
                scan.scan([archive])

    def test_native_language_selection(self):
        self.assertEqual(p.text_override(game_input.US,"fr"),"fr")
        for title in ("NPEA00122","NPHA80058","NPJA00042"):
            # No US texture key swaps in the other releases.
            self.assertEqual(p.text_override(title,"fr"),"en")

    def test_bad_input(self):
        with self.assertRaises(ValueError):
            list(p.records(pack((b"bad",b"data"))[:-1]))
        with self.assertRaises(ValueError):
            p.prepare(Path("."),game_input.US,"../unknown","fr")

    def test_switch_and_restore(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            base=game_input.US
            original=root/"original"/base
            run=root/".local"/base/"run/dev_hdd0/game"/base
            data=Path("USRDIR/DATA_PACK")
            texture="__Comp__/Demo_Tex.sdat"
            files={p.TITLE:relay(),texture:pack((b"label_us.dds",b"a"),(b"label_fr.dds",b"b")),
                   "__Comp__/untouched.sdat":b"keep"}
            for key,value in files.items():
                path=original/data/key
                path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(value)
            for key in ("PARAM.SFO","ICON0.PNG","USRDIR/EBOOT.elf"):
                (original/key).write_bytes(b"local")
            manifest={k:(len(v),hashlib.sha256(v).hexdigest()) for k,v in files.items()}
            with patch.object(game_input,"DATA",manifest),patch.object(game_input,"has_art",return_value=True):
                p.prepare(root,base,"NPJA00042","fr")
                label=run/data/texture
                self.assertNotEqual(label.read_bytes(),files[texture])
                self.assertNotEqual((run/data/p.TITLE).read_bytes(),files[p.TITLE])
                modified=label.stat().st_mtime_ns
                p.prepare(root,base,"NPHA80058","fr")
                self.assertEqual(label.stat().st_mtime_ns,modified)
                self.assertEqual((run/"USRDIR/EBOOT.elf").read_bytes(),b"local")
                p.prepare(root,base,base,"en")
                for key,value in files.items():
                    self.assertEqual((run/data/key).read_bytes(),value)
                    self.assertEqual((original/data/key).read_bytes(),value)
                stamp=root/".local"/base/("presentation-"+base+".json")
                self.assertEqual(json.loads(stamp.read_bytes())["records"],0)
                stamp.unlink()
                label.write_bytes(b"interrupted")
                p.prepare(root,base,base,"en")
                self.assertEqual(label.read_bytes(),files[texture])


if __name__=="__main__":
    unittest.main()
