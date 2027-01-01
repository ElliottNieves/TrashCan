"""Offline manifest checks. Run in the source tree or the extracted Windows kit."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class RecompLauncher(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads((ROOT / "recomplauncher.json").read_text("utf-8"))

    def test_input(self):
        m = self.manifest
        self.assertEqual((m["format"], m["repo"]), (1, "elliottn73/TrashCan"))
        game, = m["inputs"]
        self.assertEqual((game["id"], game["role"]), ("game", "game"))
        releases = json.loads((ROOT / "kit/regions/releases.json").read_text("utf-8"))
        self.assertCountEqual(game["check"]["ids"], releases.keys())
        self.assertIn({"type": "folder"}, game["formats"])
        self.assertNotIn("into", game)  # The importer copies and verifies files itself.

    def test_setup_and_rebuild(self):
        m = self.manifest
        prepare = m["prepare"]
        self.assertEqual(prepare["program"], ["TrashCanLauncher.exe"])
        # On updates the launcher omits the entire argument containing the input.
        self.assertEqual(prepare["args"], ["--prepare", "--game={input:game}"])
        self.assertTrue(prepare["keeps_copy"])
        self.assertEqual(m["folders"]["game"], [{"path": "{install}/original"}])
        self.assertCountEqual(prepare["done"], [
            "{install}/build-probe/TrashCan.exe", "{install}/.local/build-edition.txt",
            "{install}/.local/installed.txt",
        ])
        self.assertEqual(m["start"], {
            "program": ["TrashCanLauncher.exe"], "args": ["--play"], "opens": "game",
        })

    def test_portable_profile(self):
        # Back up the slot index and all slots together, never the game or build.
        self.assertEqual(self.manifest["saves"], ["{install}/saves"])
        self.assertEqual(self.manifest["config"], [
            {"format": "ini", "file": [{"path": "{install}/.local/launcher.ini"}]}
        ])
        settings = self.manifest["settings"]
        # Only key=value entries can be edited. Standalone flags stay untouched.
        self.assertCountEqual([s["id"] for s in settings], [
            "size", "fps", "focus", "counter", "masterVolume", "musicVolume", "effectsVolume",
        ])
        rates = (ROOT / "src/display_rates.inc").read_text("ascii").strip().split(",")
        for setting in settings:
            key = setting["id"]
            with self.subTest(key=key):
                if key.endswith("Volume"):
                    self.assertEqual(setting["defaults"], {key: "100"})
                    self.assertEqual(setting["slider"], {
                        "key": key, "min": 0, "max": 100, "step": 1, "format": "%d",
                    })
                    continue
                options = [choice["set"] for choice in setting["choices"]]
                self.assertIn(setting["defaults"], options)
                self.assertTrue(all(list(option) == [key] for option in options))
                if key == "fps":
                    self.assertEqual(options[-1], {"fps": "0"})
                    self.assertLessEqual({opt[key] for opt in options[:-1]}, {r.strip() for r in rates})


@unittest.skipUnless(os.name == "nt" and os.environ.get("TP_TEST_WINDOWS_LAUNCHER"),
                     "Set TP_TEST_WINDOWS_LAUNCHER to a built TrashCanLauncher.exe")
class LibraryCLI(unittest.TestCase):
    def test_no_game_and_update_check(self):
        # Use an empty installation. Never run a user's installed game or
        # open the desktop settings window in a command-line test.
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            exe = root/"TrashCanLauncher.exe"
            shutil.copyfile(os.environ["TP_TEST_WINDOWS_LAUNCHER"], exe)

            def run(*args, code):
                proc = subprocess.run([exe, *args], cwd=root, capture_output=True,
                                      timeout=12, encoding="utf-8",
                                      env={**os.environ, "RECOMPLAUNCHER": "1"})
                if proc.returncode != code:
                    errors = [path.read_text(encoding="utf-8", errors="replace")[-800:]
                              for path in (root/".local").glob("*.log")]
                    self.fail((proc.returncode, proc.stdout, proc.stderr, errors))
                return proc.stdout.splitlines()

            self.assertTrue(run("--play", code=1))
            for args in ([], ["--game=missing"], ["--game="], ["--game=a", "--game=b"]):
                self.assertTrue(run("--prepare", *args, code=2)[-1].startswith("wrong-input game "))
            # Only reproduce the presence checks. A current release should
            # leave an existing profile and save index alone on repeat setup.
            for name in ("build-probe/TrashCan.exe", "build-probe/SDL3.dll", "build-probe/libdeflate.dll",
                         "original/NPJA00042/PARAM.SFO", "original/NPJA00042/ICON0.PNG",
                         "original/NPJA00042/USRDIR/EBOOT.elf", "probe/play_options.ps1",
                         "probe/pso_warm.py", "probe/pso_history.py", ".tools/python/python.exe",
                         "play.ps1", "smoke.ps1", "av-options.ps1", "prepare-shaders.ps1"):
                (root/name).parent.mkdir(parents=True, exist_ok=True)
                (root/name).touch()
            (root/"original/NPJA00042/USRDIR/DATA_PACK").mkdir()
            (root/"saves").mkdir()
            state = {"revision.txt": "test", ".local/installed.txt": "test",
                     ".local/build-edition.txt": "NPJA00042", ".local/launcher.ini": "musicVolume=38\n",
                     "saves/active.txt": "Test"}
            for name, value in state.items():
                (root/name).write_text(value, encoding="ascii")
            self.assertEqual(run("--prepare", code=0)[-1], "progress 1 Already built")
            # Exercise the launcher's real setup protocol with a tiny fake
            # importer. No game files, compiler or installed saves are used.
            # The retained DATA_PACK directory exists but its file is gone.
            (root/"kit").mkdir()
            (root/"kit/build.py").write_text("""
from pathlib import Path
import sys
src = Path(sys.argv[1]) / 'USRDIR/DATA_PACK/test.dat'
if not src.is_file() or src.read_bytes() != b'good':
    print('Setup failed. The selected regional variant is incomplete. Check the setup log.')
    sys.exit(1)
if '--inspect' in sys.argv:
    print('BaseOptions NPJA00042=ready')
else:
    print('Preparing game build')
    Path('original/NPJA00042/USRDIR/DATA_PACK/test.dat').write_bytes(src.read_bytes())
    with open('repairs.log', 'a') as stream:
        stream.write('1')
""", encoding="utf-8")
            supplied = root/"external"
            pack = Path("USRDIR/DATA_PACK/test.dat")
            (supplied/pack).parent.mkdir(parents=True)
            (supplied/pack).write_bytes(b"good")
            retained = root/"original/NPJA00042"/pack
            option = "--game="+str(supplied)
            self.assertEqual(run("--prepare", option, code=0)[-1], "progress 1 Ready to play")
            self.assertEqual(retained.read_bytes(), b"good")
            runtime = root/".tools/python/python.exe"
            stamp = runtime.stat().st_mtime_ns
            self.assertEqual(run("--prepare", option, code=0)[-1], "progress 1 Already built")
            self.assertEqual(runtime.stat().st_mtime_ns, stamp)
            self.assertEqual((root/"repairs.log").read_text(), "1")
            notice = root/".tools/python/LICENSE.txt"
            original = notice.read_bytes()
            notice.write_bytes(b"x"*len(original))
            retained.write_bytes(b"oops")
            self.assertEqual(run("--prepare", option, code=0)[-1], "progress 1 Ready to play")
            self.assertEqual(notice.read_bytes(), original)
            self.assertEqual(retained.read_bytes(), b"good")
            self.assertEqual((root/"repairs.log").read_text(), "11")
            for name, value in state.items():
                self.assertEqual((root/name).read_text(encoding="ascii"), value)


if __name__ == "__main__":
    unittest.main()
