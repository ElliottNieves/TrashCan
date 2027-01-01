"""No game files needed. Exercise the build helper and cache framing."""
import hashlib
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import shader_bank

ROOT = Path(__file__).resolve().parents[1]


def record(profile, half=0, depth=0):
    desc = bytearray(32)
    desc[19:21] = bytes([half, depth])
    # Single terminating NOP in the two different guest word orders.
    code = struct.pack(">4I", 0, 0, 0, 1) if profile == 7003 else struct.pack(">4I", 65536, 0, 0, 0)
    return struct.pack(">8I",profile,6,96,1,32,48,16,80) + bytes(16) + desc + code


class ShaderBank(unittest.TestCase):
    def test_invalid_cached_entries(self):
        name = "V_E16801510DB89EFD_00000003.hlsl"
        header = shader_bank.cache_header(name, b"abc", 32)
        code = b"DXBC" + bytes(20) + struct.pack("<II", 32, 0)
        with tempfile.TemporaryDirectory() as tmp:
            file = Path(tmp)/"shader.bin"
            for contents in (b"", header+b"abc"+code[:-1], header+b"def"+code,
                             header+b"abc"+bytes(32), header+b"abc"+code+bytes(12)):
                file.write_bytes(contents)
                self.assertFalse(shader_bank.cached(file, name, b"abc"))
            file.write_bytes(header+b"abc"+code)
            self.assertTrue(shader_bank.cached(file, name, b"abc"))

    @unittest.skipUnless(os.name=="nt" and (ROOT/".tools/mingw/bin/clang.exe").is_file(),
                         "Requires Windows kit tools")
    def test_compile_repair_and_defer(self):
        source = b"float4 main() : SV_Target {return 1;}"
        files = shader_bank.sources([(b"P",0,b"")],struct.pack("<I",len(source))+source)
        name, = files
        with tempfile.TemporaryDirectory() as tmp:
            local = Path(tmp)
            target = local/"run/scratch/rsx_shader_cache_v2"/(name[:-5]+".bin")
            shader_bank.compile_missing(ROOT,local,files)
            self.assertTrue(shader_bank.cached(target,name,source))
            good = target.read_bytes()
            with patch.object(shader_bank.subprocess,"run",side_effect=OSError("unavailable")) as run:
                shader_bank.compile_missing(ROOT,local,files)
                run.assert_not_called()
                target.write_bytes(good[:-8])
                shader_bank.compile_missing(ROOT,local,files)
                run.assert_called_once()
                self.assertEqual(target.read_bytes(),good[:-8])
            shader_bank.compile_missing(ROOT,local,files)
            self.assertEqual(target.read_bytes(),good)

    def test_second_export_requires_recognised_program(self):
        half = record(7004, 1)
        original, = shader_bank.programs(half)
        digest = hashlib.sha256(original[2]).hexdigest()
        with patch.object(shader_bank, "DUAL_EXPORT_PROGRAM", digest):
            self.assertEqual(list(shader_bank.programs(half)),
                             [original, (b"P", 0x40, original[2])])
            self.assertEqual(len(list(shader_bank.programs(record(7004)))), 1)
            self.assertEqual(list(shader_bank.programs(record(7004, 1, 1))), [])
            changed = half[:-1] + bytes([half[-1]^1])
            self.assertEqual(len(list(shader_bank.programs(changed))), 1)

    def test_control_and_order(self):
        data = record(7003) + record(7004) + record(7004,1)
        v, p, h = shader_bank.programs(data)
        self.assertEqual(v, (b"V",0,struct.pack("<4I",0,0,0,1)))
        self.assertEqual(p, (b"P",64,data[-16:]))
        self.assertEqual(h, (b"P",0,data[-16:]))
        for bad in (data[:31], data[:95], b"x"+record(7003),
                    record(7004,2), record(7004,1,1), record(7003)[:28]+bytes(64)):
            self.assertFalse(list(shader_bank.programs(bad)))

    def test_ignores_failed_translation_and_rejects_bad_lengths(self):
        rec = list(shader_bank.programs(record(7004)))
        self.assertEqual(shader_bank.sources(rec,bytes(4)), {})
        for output in (b"", bytes(5), struct.pack("<I",30)+b"x", struct.pack("<I",1)+b"\0"):
            with self.assertRaises(ValueError):
                shader_bank.sources(rec,output)

    def test_repair_keeps_runtime_variants_and_verifies_base(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            elf = root/"test.elf"
            data = record(7003)*2
            elf.write_bytes(data)
            local = root/"private"
            bank = local/"shader-bank-v2"
            bank.mkdir(parents=True)
            runtime = bank/"runtime.hlsl"
            runtime.write_bytes(b"keep")
            with patch.object(shader_bank,"translate",return_value=struct.pack("<I",3)+b"abc") as translate:
                with self.assertRaises(ValueError):
                    shader_bank.seed(root,local,elf,"different")
                translate.assert_not_called()
                shader_bank.seed(root,local,elf,hashlib.sha256(data).hexdigest())
                self.assertEqual(len(translate.call_args.args[1]),1)
            self.assertEqual(runtime.read_bytes(),b"keep")
            self.assertEqual((bank/"V_E16801510DB89EFD_00000003.hlsl").read_bytes(),b"abc")

    @unittest.skipUnless(os.name=="nt" and (ROOT/".tools/mingw/bin/clang.exe").is_file()
                         and (ROOT/"ps3recomp/libs/video/rsx_vp_decompiler.c").is_file()
                         and (ROOT/"build-probe").is_dir(), "Requires extracted kit")
    def test_bundled_translators(self):
        records = list(shader_bank.programs(record(7003)+record(7004)))
        files = shader_bank.sources(records,shader_bank.translate(ROOT,records))
        self.assertEqual({k[0] for k in files},{"P","V"})
        self.assertTrue(all(b"main(" in text for text in files.values()))
