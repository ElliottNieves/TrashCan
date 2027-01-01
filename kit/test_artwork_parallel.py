"""Exercise the offline UI scheduler using synthetic BC textures only."""
import hashlib
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch

import artwork
import ui_catalog


ROOT=Path(__file__).resolve().parents[1]
CXX=ROOT/".tools/mingw/bin/clang++.exe"
DLL=ROOT/"build-probe/libdeflate.dll"


def dds(seed):
    # Include the old channel-thread threshold and both colour and alpha edges.
    w,h=(512,256) if seed in (0,1) else (32,16)
    fmt=(b"DXT1",b"DXT3",b"DXT5")[seed%3]
    data=bytearray(128)
    struct.pack_into("<4sI4xII",data,0,b"DDS ",124,h,w)
    data[84:88]=fmt
    block=bytes((seed+31*i)%256 for i in range(8 if fmt==b"DXT1" else 16))
    return bytes(data)+block*(w*h//16)


class ParallelArtwork(unittest.TestCase):
    def test_shared_sheets_are_queued_once(self):
        data=dds(2)
        records=[(b"Menu_UI",name,0,len(data)) for name in (b"ACCEPT_us.dds",b"CANCEL_us.dds")]
        with patch.object(artwork.overlay,"read_verified",return_value=data), \
             patch.object(artwork.presentation,"records",return_value=records), \
             patch.object(artwork.overlay,"unpack",side_effect=lambda blob:blob):
            rows=list(artwork.textures([(None,"one",{}),(None,"two",{})],"en"))
        self.assertEqual([(key,label) for key,label,*_ in rows],[(ui_catalog.renderer_key(data),"menu/ACCEPT_us")])

    @unittest.skipUnless(os.name=="nt" and CXX.is_file() and DLL.is_file(),"Needs the Windows kit compiler and libdeflate")
    def test_worker_outputs_and_errors(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            exe=folder/".tools/artwork.exe"
            exe.parent.mkdir()
            (folder/"build-probe").mkdir()
            shutil.copyfile(DLL,folder/"build-probe/libdeflate.dll")
            subprocess.run([CXX,"-O1","-std=c++17","-static",ROOT/"kit/artwork.cpp",
                            "-lgdiplus","-o",exe],check=True)
            subprocess.run([exe,"verify"],check=True,timeout=10)
            sheets={ui_catalog.renderer_key(data):data for data in map(dds,range(53))}
            lines=[f"{key}\t{'sharp' if i%3==2 else 'display'}\t{2 if i%2 else 4}\tmenu/sample{i}\n"
                   for i,key in enumerate(sheets)]

            def build(name,count,rows,corrupt=False):
                work=folder/name
                work.mkdir()
                for key,data in sheets.items():
                    (work/(key+".dds")).write_bytes(data[:-1] if corrupt else data)
                (work/"jobs.tsv").write_bytes("".join(rows).encode("ascii"))
                result=subprocess.run([exe,"interface"],cwd=work,capture_output=True,text=True,timeout=15,
                                      env=dict(os.environ,TP_ART_WORKERS=str(count)))
                output={p.stem:hashlib.sha256(p.read_bytes()).digest() for p in work.glob("*.tprgba")}
                return result,output

            serial,expected=build("single",1,lines)
            parallel,actual=build("pool",4,lines)
            for result in (serial,parallel):
                self.assertEqual(result.returncode,0,result.stderr)
                self.assertEqual(result.stdout.splitlines(),[f"Preparing Enhanced UI  {i} textures" for i in (25,50)])
            self.assertEqual(expected.keys(),sheets.keys())
            self.assertEqual(actual,expected)
            duplicate,out=build("duplicate",4,lines+[lines[0]])
            self.assertNotEqual(duplicate.returncode,0)
            self.assertIn("Duplicate UI texture key",duplicate.stderr)
            self.assertFalse(out)
            broken,out=build("broken",4,lines,corrupt=True)
            self.assertNotEqual(broken.returncode,0)
            self.assertIn("Short BC level",broken.stderr)
            self.assertFalse(out)


if __name__=="__main__":
    unittest.main()
