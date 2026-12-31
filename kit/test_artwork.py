"""Synthetic checks for the local UI and title generator. No retail artwork."""
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import artwork
import game_input
import regions
import ui_catalog


class ArtworkTest(unittest.TestCase):
    def test_regional_layouts(self):
        self.assertEqual(set(artwork.MODELS),set(game_input.EDITION_INFO))
        self.assertEqual(artwork.MODELS[regions.US],artwork.MODELS[regions.EU])
        self.assertEqual(len(set(artwork.MODELS.values())),5)
        self.assertEqual(artwork.default_language(regions.EU),"en-gb")
        self.assertEqual(artwork.default_language(regions.JP),"ja")

    def test_title_indices(self):
        # One standalone triangle and a second triangle sharing its last edge.
        data=struct.pack(">HHHBxBB",0,0,1,0,0,0xd0)
        self.assertEqual(artwork.triangles(data,6,4),[0,1,2,2,1,3])
        reuse=struct.pack(">HHHBxBBB",1,0,1,2,0x10,0xd0,0)
        self.assertEqual(artwork.triangles(reuse,6,3),[0,1,2,2,1,0])
        with self.assertRaises(ValueError):
            artwork.triangles(data,6,5)
        with self.assertRaises(ValueError):
            artwork.triangles(data,4,4)
        with self.assertRaises(ValueError):
            artwork.triangles(reuse[:-1],6,3)

    def test_category_and_locale(self):
        self.assertEqual(ui_catalog.classify("PressStart","PRESS_START_uk.dds"),"title")
        self.assertEqual(ui_catalog.classify("Menu_UI","ACCEPT_fr.dds"),"menu")
        self.assertFalse(ui_catalog.classify("bike","ACCEPT_us.dds"))
        self.assertFalse(ui_catalog.classify("UI","icon.hkx"))
        self.assertFalse(ui_catalog.active("Manual_fr","Manual_fr_01.dds","en"))
        self.assertTrue(ui_catalog.active("Manual_fr","Manual_fr_01.dds","fr"))
        self.assertTrue(ui_catalog.active("PressStart","PRESS_START.dds","ja"))

    def test_shared_texture_key(self):
        dds=bytearray(128+8)
        struct.pack_into("<4sI4xII",dds,0,b"DDS ",124,4,4)
        dds[84:88]=b"DXT1"
        key=ui_catalog.renderer_key(dds)
        dds[64]=1 # unused DDS metadata is not part of the runtime upload
        self.assertEqual(key,ui_catalog.renderer_key(dds))
        dds[-1]=1
        self.assertNotEqual(key,ui_catalog.renderer_key(dds))
        with self.assertRaises(ValueError):
            ui_catalog.renderer_key(dds[:-1])

    def test_sheet_recipes(self):
        cases=[
            ("splash/KIDOU_LOGO_03",1024,1024,"display",4),
            ("title/PRESS_START_us",1024,256,"display",4),
            ("menu/ACCEPT_us",128,64,"display",4),
            ("menu/StaffRoll_1",512,4096,"display",2),
            ("manual/Manual_fr_01",1024,1024,"display",4),
            ("results/RANK_A",256,256,"display",4),
            ("hud/head",512,512,"sharp",2),
            ("hud/icon",32,32,"sharp",4),
            ("title/oubei_mozi",1024,1024,"sharp",2),
        ]
        for label,w,h,mode,scale in cases:
            with self.subTest(sheet=label):
                self.assertEqual(ui_catalog.recipe(label,w,h),(mode,scale))

    def test_calibration_invalidates_old_cache(self):
        inputs=artwork.UI_SOURCES
        with tempfile.TemporaryDirectory() as folder,patch.object(artwork,"SOURCE",Path(folder)):
            for name in ("ui_fit.h","ui_edges.inc","ui_type.h","ui_ranks.h"):
                self.assertIn(name,inputs)
                path=Path(folder)/name
                path.write_bytes(b"old")
                prev=artwork.revision((name,))
                path.write_bytes(b"new")
                self.assertNotEqual(artwork.revision((name,)),prev)

    def test_cache_reuse_and_repair(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            code="a"*64
            def compile_ui(command,cwd,check):
                self.assertEqual((cwd/"jobs.tsv").read_bytes(),
                                 (code+"\tdisplay\t2\tmenu/sample\n").encode())
                (cwd/(code+".tprgba")).write_bytes(struct.pack("<8sII",b"TPRGBA1",8,8)+bytes(256))
            with patch.object(artwork,"LOCAL",root),patch.object(artwork,"ui_folders",return_value=[]), \
                patch.object(artwork,"ensure_compiler"),patch.object(artwork,"subprocess") as process, \
                patch.object(artwork,"textures",return_value=[(code,"menu/sample",4,4,2,b"sample")]):
                process.run.side_effect=compile_ui
                artwork.interface(regions.US,regions.US,"en")
                artwork.interface(regions.US,regions.EU,"en")
                artwork.interface(regions.US,regions.EU,"fr")
                self.assertEqual(process.run.call_count,1)
                cache=root/"ui-enhanced"
                (cache/(code+".tprgba")).write_bytes(b"short")
                artwork.interface(regions.US,regions.US,"fr")
                self.assertEqual(process.run.call_count,2)
                self.assertTrue(ui_catalog.intact(cache,cache/"ready.tsv"))

    def test_first_draw_order(self):
        for language,(code,_,manual) in artwork.presentation.LANGUAGES.items():
            with self.subTest(language=language):
                first="manual/Manual_"+manual+"_00"
                second="manual/Manual_"+manual+"_01"
                labels=["menu/unused","manual/Manual_ae_00","hud/icon","title/TMsan",
                        second,"results/GAMEOVER","menu/Tuika_tex","menu/SLIDE_HAIKEI",first]
                rows=[f"{i:064x}\t{name}\t4x4\t8x8\t20\n" for i,name in enumerate(labels)]
                ordered=artwork.preload_order(rows,language)
                self.assertCountEqual(ordered,rows)
                self.assertEqual(artwork.preload_order(ordered,language),ordered)
                by_name=[row.split("\t")[1] for row in ordered]
                self.assertEqual(set(by_name[:4]),
                                 {first,"menu/SLIDE_HAIKEI","menu/Tuika_tex","results/GAMEOVER"})
                self.assertLess(by_name.index("hud/icon"),by_name.index(second))
                for name in ("next","hold","tmp"):
                    stem="hud/"+name
                    preferred=stem+("_"+code if code else "")
                    candidates=[stem+"_vs",stem+("_us" if not code else ""),preferred]
                    rows=[f"{i:064x}\t{label}\t4x4\t8x8\t20\n" for i,label in enumerate(candidates)]
                    self.assertEqual(artwork.preload_order(rows,language)[0],rows[-1])
                if code:
                    rows=[f"{i:064x}\tresults/GAMEOVER{tail}\t4x4\t8x8\t20\n"
                          for i,tail in enumerate(("", "_"+code))]
                    self.assertEqual(artwork.preload_order(rows,language)[0],rows[-1])

    def test_pause_and_play_before_unused_translations(self):
        for language,(code,_,manual) in artwork.presentation.LANGUAGES.items():
            with self.subTest(language=language):
                suffix="_"+code if code else ""
                other="_fr" if code!="fr" else "_us"
                wanted=["hud/Outlamp","hud/score_11","hud/number","hud/Good"+suffix,
                        "menu/PAUSETEX"+suffix,"menu/PauseRelease"+suffix,"menu/RETRY"+suffix,
                        "menu/Returntomenu"+suffix,"menu/MainDish_babo"+suffix,
                        "menu/SSP_Bonus00"+suffix,"manual/Manual_"+manual+"_00"]
                extra=["menu/PAUSETEX"+other,"hud/Good"+other,"menu/ma"+other,"hud/next_vs",
                       "menu/StaffRoll_1","splash/KIDOU_US_03"]
                rows=[f"{i:064x}\t{name}\t4x4\t8x8\t20\n" for i,name in enumerate(extra+wanted)]
                ordered=artwork.preload_order(rows,language)
                self.assertCountEqual(ordered,rows)
                self.assertCountEqual(ordered[:len(wanted)],rows[len(extra):])
                self.assertEqual(artwork.preload_order(ordered,language),ordered)

    def test_existing_manifest_upgrades_without_regenerating_art(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            pack=root/"ui-enhanced"
            pack.mkdir()
            rows=[]
            for i,label in enumerate(("menu/unused","menu/st3_us","results/GAMEOVER","menu/ma_uk")):
                code=f"{i:064x}"
                texture=struct.pack("<8sII",b"TPRGBA1",8,8)+bytes([i])*256
                (pack/(code+".tprgba")).write_bytes(texture)
                rows.append(f"{code}\t{label}\t4x4\t8x8\t{len(texture)}\n")
            ready=pack/"ready.tsv"
            # A valid older index can end directly after the size field.
            ready.write_bytes("".join(rows).rstrip().encode("ascii"))
            stamp=artwork.revision(artwork.UI_SOURCES)+" en-gb "
            (pack/"active.txt").write_text(stamp)
            with patch.object(artwork,"LOCAL",root),patch.object(artwork,"ui_folders",return_value=[]), \
                 patch.object(artwork,"ensure_compiler",side_effect=AssertionError("recompiled")):
                artwork.interface(regions.EU,regions.EU,"en-gb")
                self.assertEqual(ready.read_text().splitlines(keepends=True),[rows[i] for i in (2,3,0,1)])
                with patch.object(Path,"replace",side_effect=AssertionError("rewrote ordered index")):
                    artwork.interface(regions.EU,regions.EU,"en-gb")
