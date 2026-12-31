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
