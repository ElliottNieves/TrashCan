"""Every installation has one code source and one game executable, even with four sets of assets."""
import contextlib
import io
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from types import SimpleNamespace
import build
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

    def run_build(self,title,fail=False):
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
            prepare.build(self.root,self.root/".local"/title,self.root/"test.elf","1",run,title)

    def test_one_target_and_cache(self):
        for title in regions.PROFILES:
            self.run_build(title)
            self.assertIn("--fresh",self.calls[-2])
            self.assertEqual(list(self.output.rglob("*.exe")),[self.output/"TrashCan.exe"])
            self.assertEqual((self.output/"TrashCan.exe").read_text(),title)
            before=len(self.calls)
            self.run_build(title)
            self.assertEqual(len(self.calls),before+1)

    def test_only_byte_identical_generated_sources_keep_timestamps(self):
        same=self.output/"tp_atrac_ppu.cpp"
        other=self.output/"edited.inc"
        removed=self.output/"removed.c"
        obj=self.output/"object.obj"
        for path in (same,other,removed,obj):
            path.write_bytes(b"source")
            os.utime(path,(1000000,1000000))
        before=same.stat().st_mtime_ns
        snapshot=prepare.generated_inputs(self.output)
        removed.unlink()
        same.write_bytes(b"source")
        other.write_bytes(b"edited")
        obj.write_bytes(b"source")
        self.assertEqual(prepare.preserve_identical_inputs(snapshot),1)
        self.assertEqual(same.stat().st_mtime_ns,before)
        self.assertGreater(other.stat().st_mtime_ns,before)
        self.assertGreater(obj.stat().st_mtime_ns,before)
        self.assertFalse(removed.exists())

    def test_reuse_requires_same_base_and_intact_toolchain(self):
        self.run_build(regions.JP)
        (self.root/".local").mkdir()
        (self.root/".local/build-edition.txt").write_text(regions.JP)
        source=self.root/"src"
        source.mkdir()
        with patch.object(prepare,"compatible_cache",return_value=True), \
                patch.object(prepare,"generated_inputs",return_value={}) as capture:
            (source/"hook.inc").write_bytes(b"new version")
            self.run_build(regions.JP)
            capture.assert_called_once()
            self.assertNotIn("--fresh",self.calls[-2])
            capture.reset_mock()
            self.run_build(regions.US)
            capture.assert_not_called()
            self.assertIn("--fresh",self.calls[-2])
            os.utime(self.root/".tools/ready",(2000000000,2000000000))
            self.run_build(regions.JP)
            capture.assert_not_called()
            self.assertIn("--fresh",self.calls[-2])

    def test_incremental_reconfigure_requires_matching_cmake_inputs(self):
        args=["cmake","--fresh","-DRECOMP_DIR:PATH=originals","-DCMAKE_C_FLAGS=-O2"]
        path=self.output/"CMakeCache.txt"
        self.assertFalse(prepare.compatible_cache(self.root,args))
        cache=(f"CMAKE_CACHEFILE_DIR:INTERNAL={self.output.as_posix()}\n"
               f"CMAKE_HOME_DIRECTORY:INTERNAL={self.root.as_posix()}/ps3recomp/templates/project\n"
               "CMAKE_GENERATOR:INTERNAL=Ninja\nRECOMP_DIR:PATH=originals\nCMAKE_C_FLAGS:STRING=-O2\n")
        path.write_text(cache,encoding="utf-8")
        self.assertTrue(prepare.compatible_cache(self.root,args))
        for bad in (cache.replace("originals","another"),cache.replace("-O2","-O0"),
                    cache+"TP_EASTERN_RELEASE:BOOL=ON\n",cache.replace("Ninja","Make")):
            path.write_text(bad,encoding="utf-8")
            self.assertFalse(prepare.compatible_cache(self.root,args))

    def setup_game(self,*args):
        with contextlib.ExitStack() as stack:
            stack.enter_context(contextlib.redirect_stdout(io.StringIO()))
            mock=lambda *a,**kw: stack.enter_context(patch.object(*a,**kw))
            mock(build,"ROOT",self.root)
            mock(build,"EXE",self.output/"TrashCan.exe")
            mock(build.sys,"argv",["build.py",str(self.root),*args])
            mock(build.os,"chdir")
            copies=[]
            for title in regions.PROFILES:
                files=dict.fromkeys(("USRDIR/EBOOT.elf","PARAM.SFO","ICON0.PNG","USRDIR/DATA_PACK/pack"))
                copies.append(SimpleNamespace(title=title,ready=True,art=True,missing=[],
                                              files=files,problem=lambda:"OK"))
            mock(build,"Collection").return_value.__enter__.return_value.scan.return_value=copies
            mock(build.toolchain,"sha",side_effect=lambda elf:regions.RELEASES[elf.parents[1].name]["elf"][1])
            generate=mock(build.artwork,"interface")
            imported=mock(build.game_input,"import_game")
            tools=mock(build.toolchain,"prepare")
            lift=mock(build,"lift")
            bank=mock(build.shader_bank,"seed")
            link=mock(prepare,"build")
            build.main()
            if "--edition" in args:
                base=args[args.index("--edition")+1]
                generate.assert_called_once_with(base,base,build.artwork.default_language(base))
                bank.assert_called_once_with(self.root,self.root/".local"/base,
                    self.root/"original"/base/"USRDIR/EBOOT.elf",regions.RELEASES[base]["elf"][1])
            else:
                generate.assert_not_called()
                bank.assert_not_called()
            data={dst.name:files for (_,files,dst),kw in imported.call_args_list}
            self.assertEqual(set(data),set(regions.PROFILES))
            for files in data.values():
                self.assertIn("USRDIR/DATA_PACK/pack",files)
            code=[title for title,files in data.items() if "USRDIR/EBOOT.elf" in files]
            return code,tools,lift,link

    def test_multiple_copies_need_an_explicit_choice(self):
        with self.assertRaisesRegex(ValueError,"Choose a base regional variant"):
            self.setup_game()
        self.assertFalse((self.root/".local/build-edition.txt").exists())

    def test_base_choices_explain_missing_files(self):
        items=[SimpleNamespace(title=t,ready=not missing,missing=missing) for t,missing in
               [(regions.US,[]),(regions.EU,["USRDIR/EBOOT.elf"]),(regions.JP,["PARAM.SFO"])]]
        self.assertEqual(build.base_options(items),
                         "BaseOptions NPUA80247=ready NPEA00122=elf NPJA00042=incomplete")

    def test_multiple_complete_copies(self):
        for title in regions.PROFILES:
            code,tools,lift,link=self.setup_game("--edition",title)
            self.assertEqual(code,[title])
            for step in (tools,lift,link):
                step.assert_called_once()
            self.assertEqual(lift.call_args.args[-1],title)
            self.assertEqual(link.call_args.args[-1],title)
            self.assertEqual((self.root/".local/build-edition.txt").read_text(),title)

    def test_add_assets_never_builds_or_imports_code(self):
        (self.output/"TrashCan.exe").write_bytes(b"installed")
        (self.root/".local").mkdir()
        (self.root/".local/installed.txt").touch()
        marker=self.root/".local/build-edition.txt"
        marker.write_text(regions.JP)
        code,tools,lift,link=self.setup_game("--add-assets")
        self.assertEqual(code,[])
        for step in (tools,lift,link):
            step.assert_not_called()
        self.assertEqual(marker.read_text(),regions.JP)
        self.assertEqual((self.output/"TrashCan.exe").read_bytes(),b"installed")

    def test_existing_game_can_add_assets_without_a_rebuild(self):
        (self.root/".local").mkdir()
        (self.root/".local/installed.txt").touch()
        for name in ("TrashCanGame.exe","TrashCanPlayer.exe"):
            with self.subTest(legacy=name):
                existing=self.output/name
                existing.write_bytes(b"previous build")
                code,tools,lift,link=self.setup_game("--add-assets")
                self.assertEqual(code,[])
                for step in (tools,lift,link):
                    step.assert_not_called()
                self.assertFalse((self.output/"TrashCan.exe").exists())
                self.assertEqual(existing.read_bytes(),b"previous build")
                existing.unlink()

    def test_failed_switch_invalidates_configuration(self):
        self.run_build(regions.EU)
        with self.assertRaisesRegex(RuntimeError,"interrupted"):
            self.run_build(regions.JP,fail=True)
        self.assertFalse((self.output/"configured.sha256").exists())
        self.assertEqual((self.output/"TrashCan.exe").read_text(),regions.EU)
        self.run_build(regions.EU)
        self.assertIn("--fresh",self.calls[-2])
