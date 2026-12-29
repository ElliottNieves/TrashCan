"""Ensure alternate players cannot overwrite the installed player or its marker."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import prepare
import regions


class GameplayBuild(unittest.TestCase):
    def setUp(self):
        folder=tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root=Path(folder.name)
        self.output=self.root/"build-probe"
        self.output.mkdir()
        (self.root/".tools").mkdir()
        (self.root/".tools/ready").write_bytes(b"ready")
        (self.output/"build.ninja").touch()
        (self.output/"tp_atrac_ppu.cpp").touch()
        self.calls=[]

    def run_build(self,title,alternate=False,fail=False):
        def run(*args):
            self.calls.append(args)
            if "--fresh" in args and fail:
                raise RuntimeError("interrupted")
            if "--target" in args:
                name=args[args.index("--target")+1]
                destination=self.output/name
                destination.parent.mkdir(parents=True,exist_ok=True)
                destination.write_text(title)
        with patch.object(prepare,"materialise"), patch.object(prepare.subprocess,"check_output",
                return_value="job\n"*25), contextlib.redirect_stdout(io.StringIO()):
            prepare.build(self.root,self.root/".local"/title,self.root/"test.elf","1",run,title,alternate)

    def test_separate_link_and_cache(self):
        self.run_build(regions.US)
        for title in (regions.JP,regions.EU,regions.ASIA):
            self.run_build(title,True)
            folder=self.output/"players"/title
            self.assertIn("-DTP_PLAYER_DIR="+folder.as_posix(),self.calls[-2])
            self.assertEqual((folder/"TrashCanPlayer.exe").read_text(),title)
            self.assertEqual((self.output/"TrashCanPlayer.exe").read_text(),regions.US)
            before=len(self.calls)
            self.run_build(title,True)
            self.assertEqual(len(self.calls),before+1)
        self.run_build(regions.ASIA)
        self.assertIn("--fresh",self.calls[-2])
        self.assertEqual((self.output/"TrashCanPlayer.exe").read_text(),regions.ASIA)

    def test_failed_switch_invalidates_configuration(self):
        self.run_build(regions.EU)
        with self.assertRaisesRegex(RuntimeError,"interrupted"):
            self.run_build(regions.JP,True,True)
        self.assertFalse((self.output/"configured.sha256").exists())
        self.assertEqual((self.output/"TrashCanPlayer.exe").read_text(),regions.EU)
        self.run_build(regions.EU)
        self.assertIn("--fresh",self.calls[-2])
