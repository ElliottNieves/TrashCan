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

    def test_cache_reuse_and_repair(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder)
            code="a"*64
            def compile_ui(command,cwd,check):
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
