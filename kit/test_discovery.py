"""Synthetic import fixtures. No game, compiler or network required."""
import hashlib
import io
from pathlib import Path
import tarfile
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from discovery import Collection
import game_input as gi
import regions as r

A,B=r.US,r.EU
BOOT="USRDIR/EBOOT.elf"
PACK="USRDIR/DATA_PACK/"
def signature(data):
    return len(data),hashlib.sha256(data).hexdigest()

class DiscoveryTests(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name)
        for obj,name,value in [
            (gi,"REGIONS",{A:"first",B:"second"}),
            (gi,"EDITION_INFO",{t:{"PARAM.SFO":signature(t.encode()),"ICON0.PNG":signature(b"icon")} for t in (A,B)}),
            (r,"RELEASES",{t:{"elf":signature(b"elf"+t.encode())} for t in (A,B)}),
            (r,"PACKS",{t:{"__Comp__/first.sdat":signature(b"pack"+t.encode()),
                           "__RAW__/template":signature(b"shared")} for t in (A,B)})]:
            target=patch.object(obj,name,value)
            target.start()
            self.addCleanup(target.stop)

    def file(self,name,data):
        path=self.root/name
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(data)
        return path

    def archive(self,name,items,method=zipfile.ZIP_DEFLATED):
        path=self.root/name
        with zipfile.ZipFile(path,"w",compression=method) as z:
            for key,data in items.items():
                z.writestr(key,data)
        return path

    def folder(self,t=A):
        path="wrap/dev_hdd0/game/"+t+"/"
        for name,data in [("PARAM.SFO",t.encode()),("ICON0.PNG",b"icon"),
                          (BOOT,b"elf"+t.encode()),(PACK+"__Comp__/first.sdat",b"pack"+t.encode()),
                          (PACK+"__RAW__/template",b"shared")]:
            self.file(path+name,data)
        return self.root/path

    def test_standard_folder_and_inner_selections(self):
        for t in (A,B):
            path=self.folder(t)
            for key in ("","PARAM.SFO",BOOT,"USRDIR",PACK,PACK+"__RAW__",PACK+"__Comp__/first.sdat"):
                with self.subTest(edition=t,key=key), Collection() as scan:
                    item,=scan.scan([path/key])
                    self.assertTrue(item.ready)
                    self.assertEqual(item.title,t)

    def test_asset_scan_of_complete_copy_excludes_code(self):
        path=self.folder()
        with Collection(assets_only=True) as scan:
            item,=scan.scan([path])
            self.assertFalse(item.ready)
            self.assertTrue(item.art)
            self.assertEqual(item.missing,[])
            self.assertNotIn(BOOT,item.files)
            self.assertNotIn(r.RELEASES[A]["elf"][1],scan.found)
            self.assertIn("assets verified",item.problem())
        (path/BOOT).unlink()
        with Collection(assets_only=True) as scan:
            resources,=scan.scan([path])
            self.assertEqual(item.files,resources.files)
        with Collection() as scan:
            setup,=scan.scan([path])
            self.assertEqual(setup.missing,[BOOT])
            self.assertFalse(setup.ready)

    def test_split_renamed_duplicates_and_canonical_copy(self):
        loose=self.file("split/名前.elf.bin",b"elf"+A.encode())
        self.file("misc/data/first.sdat",b"x"*13)
        self.file("misc/other/FIRST",b"pack"+A.encode())
        z=self.archive("meta.ZIP",{"title.cfg":A.encode(),"ICON":b"icon","save":b"shared","unused.rap":b"private"})
        out=self.root/"result"
        with Collection() as scan:
            item,=scan.scan([z,self.root/"misc",loose,z,loose])
            self.assertTrue(item.ready)
            gi.import_game(scan,item.files,out)
        self.assertEqual((out/PACK/"__Comp__/first.sdat").read_bytes(),b"pack"+A.encode())
        self.assertEqual((out/BOOT).read_bytes(),loose.read_bytes())
        self.assertEqual(sum(p.is_file() for p in out.rglob("*")),5)

    def test_shared_files_do_not_imply_an_edition(self):
        with Collection() as scan,self.assertRaisesRegex(ValueError,"shared"):
            scan.scan([self.file("data",b"shared")])

    def test_mixed_zip_with_different_same_size_packs(self):
        items={t+"/meta":t.encode() for t in (A,B)}
        items.update({t+"/eboot.bin":b"elf"+t.encode() for t in (A,B)})
        items.update({"art":b"icon","save":b"shared","B/first.sdat":b"pack"+B.encode()})
        z=self.archive("both.zip",items,zipfile.ZIP_STORED)
        with Collection() as scan:
            a,b=scan.scan([z])
            self.assertEqual(a.missing,[PACK+"__Comp__/first.sdat"])
            self.assertTrue(b.ready)
            self.assertTrue(a.art)
            self.assertIn("first.sdat",a.problem())

    def test_contents_over_names(self):
        path=self.folder()
        (path/BOOT).rename(path/"USRDIR/EBOOT.BIN")
        self.file("extra/pkg.rap",b"elf"+B.encode())
        self.file("extra/other.PKG",b"pack"+B.encode())
        with Collection() as scan:
            item,=scan.scan([self.root])
            self.assertTrue(item.ready)
        with Collection() as scan,self.assertRaisesRegex(ValueError,"executable"):
            scan.scan([path],self.file("bad.elf",b"bad"+A.encode()))

    def test_nested_zip_and_compressed_tar(self):
        inner=self.archive("part.zip",{"a":A.encode(),"b":b"icon","c":b"elf"+A.encode()},zipfile.ZIP_BZIP2)
        outer=self.archive("outer.zip",{"wrapper/inner.zip":inner.read_bytes()})
        path=self.root/"packs.tar.gz"
        with tarfile.open(path,"w:gz") as tar:
            for name,data in [("d",b"pack"+A.encode()),("e",b"shared")]:
                entry=tarfile.TarInfo(name)
                entry.size=len(data)
                tar.addfile(entry,io.BytesIO(data))
        with Collection() as scan:
            item,=scan.scan([outer,path])
            self.assertTrue(item.ready)
            gi.import_game(scan,item.files,self.root/"out")
            tmp=scan.scratch
        self.assertFalse(tmp.exists())
        self.assertEqual((self.root/"out"/PACK/"__RAW__/template").read_bytes(),b"shared")

    def test_traversal_and_unreadable_archives(self):
        bad=self.archive("unsafe.zip",{"wrap/../evil":b"icon"})
        with Collection() as scan,self.assertRaisesRegex(ValueError,"Unsafe"):
            scan.scan([bad])
        with Collection() as scan,self.assertRaisesRegex(ValueError,"archive"):
            scan.scan([self.file("corrupt.zip",b"bad")])

    def test_numbered_parts(self):
        archive=self.archive("source.zip",{"art":b"icon","meta":A.encode(),"save":b"shared"})
        blob=archive.read_bytes()
        first=self.file("split/data.zip.001",blob[:40])
        self.file("split/data.zip.002",blob[40:])
        self.file("loose/t.66600",b"pack")
        self.file("loose/t.66601",A.encode())
        self.file("loose/app.part1",b"elf")
        self.file("loose/app.part2",A.encode())
        with Collection() as scan:
            item,=scan.scan([first,self.root/"loose"])
            self.assertTrue(item.ready)
        self.assertEqual(first.read_bytes(),blob[:40])

    def test_wrong_extension_and_unrelated_files(self):
        folder=self.folder()
        (folder/BOOT).rename(folder/"loose.bin")
        (folder/PACK/"__Comp__/first.sdat").rename(folder/"readable.dec")
        self.file("misc/untouched.rap",b"elf"+B.encode())
        self.file("misc/duplicate.tmp",b"icon")
        with Collection() as scan:
            item,=scan.scan([self.root])
            self.assertEqual(item.title,A)
            self.assertTrue(item.ready)

    def test_wrongly_labelled_part_cannot_fill_an_edition(self):
        folder=self.folder()
        (folder/PACK/"__Comp__/first.sdat").write_bytes(b"pack"+B.encode())
        with Collection() as scan:
            entries={e.title:e for e in scan.scan([folder])}
            self.assertFalse(any(e.ready for e in entries.values()))
            self.assertEqual(entries[A].missing,[PACK+"__Comp__/first.sdat"])

    def test_changed_source_never_installed(self):
        path=self.folder()
        out=self.root/"out"
        with Collection() as scan:
            item,=scan.scan([path])
            (path/BOOT).write_bytes(b"elf"+B.encode())
            with self.assertRaisesRegex(ValueError,"changed"):
                gi.import_game(scan,{BOOT:item.files[BOOT]},out)
            self.assertFalse((out/BOOT).exists())

if __name__=="__main__":
    unittest.main()
