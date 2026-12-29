"""No game data. Exercise PC backup, switching and region hand-off with fixtures."""
from pathlib import Path
import tempfile
import unittest
import zipfile

from saves import BASES, DATA, RECORD, Slots, backup, files, restore


def make(root,base,byte):
    folder=root/DATA/(base+"-AUTO-")
    folder.mkdir(parents=True,exist_ok=True)
    (folder/RECORD).write_bytes(bytes([byte])*2448)
    (folder/"PARAM.PFD").write_bytes(b"GOMI-REC\n")
    (folder/"PARAM.SFO").write_bytes(b"\x00PSFtest")
    return folder


class SaveTests(unittest.TestCase):
    def setUp(self):
        tmp=tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root=Path(tmp.name)
        self.slots=Slots(self.root,BASES[0])

    def test_legacy_and_slot_isolation(self):
        s=self.slots
        old=make(s.legacy,s.base,1)
        self.assertEqual(s.prepare(),"Main")
        self.assertNotEqual(old,s.record())
        self.assertEqual(files(old),files(s.record()))
        make(s.slot("Main"),s.base,2)
        s.create("New game")
        self.assertIsNone(s.record())
        make(s.slot("New game"),s.base,3)
        self.assertEqual(Slots(self.root,s.base).active,"New game")
        s.select("Main")
        s.prepare()
        self.assertEqual(files(s.record())[RECORD][0],2)
        self.assertEqual(files(old)[RECORD][0],1)
        self.assertEqual(restore(s.slot("Main")/"previous.zip")[1][RECORD][0],2)

    def test_portable_backup_and_rebuild(self):
        s=self.slots
        origin=make(s.slot("Main"),s.base,47)
        payload=files(origin)
        path=self.root/"copy.zip"
        backup(path,origin)
        s.create("Restored",path)
        for b in BASES:
            target=Slots(self.root,b)
            target.prepare()
            self.assertEqual(target.record().name,b+"-AUTO-")
            self.assertEqual(files(target.record()),payload)
            target.export(self.root,b)
            self.assertEqual((self.root/(b+"-AUTO-")/RECORD).read_bytes(),payload[RECORD])
            with self.assertRaises(FileExistsError):
                target.export(self.root,b)
        self.assertEqual(files(origin),payload)

    def test_new_profile_cannot_overwrite(self):
        for n in ("main","../x","x/y","A.","LPT1","..","","x "*40):
            with self.assertRaises(ValueError):
                self.slots.create(n)
        self.slots.create("Test")
        with self.assertRaises(ValueError):
            self.slots.create("test")

    def test_damaged_record_keeps_previous(self):
        s=self.slots
        live=make(s.slot("Main"),s.base,32)
        s.prepare()
        (live/RECORD).write_bytes(b"")
        with self.assertRaises(ValueError):
            s.prepare()
        self.assertEqual(restore(s.slot("Main")/"previous.zip")[1][RECORD][0],32)

    def test_bad_zip_never_extracts_or_switches(self):
        p=self.root/"wrong.zip"
        with zipfile.ZipFile(p,"w") as z:
            z.writestr(BASES[1]+"-AUTO-/../../bad","oops")
        with self.assertRaises(ValueError):
            self.slots.create("Bad",p)
        self.assertEqual(self.slots.list(),["Main"])
        self.assertFalse((self.root/"bad").exists())
