"""Compare a published Windows kit with the current Git commit, without running it."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parent


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check(path, version):
    rev = git("rev-parse", "HEAD").decode().strip()
    source = git("archive", "--format=zip", rev, "--", "README.md", "CHANGELOG.md",
                 "THIRD_PARTY.md", "recomplauncher.json", "docs", "kit", "src", ":(exclude)kit/portable.py")
    result = {"commit": rev, "version": version, "asset": path.name,
              "sha256": digest(path.read_bytes()), "size": path.stat().st_size}
    with zipfile.ZipFile(io.BytesIO(source)) as reference, zipfile.ZipFile(path) as kit:
        manifest = json.loads(reference.read("kit/portable.json"))
        required = {i.filename for i in reference.infolist() if not i.is_dir()}
        expected = required | {"tools/"+n for n in manifest} | {"TrashCanLauncher.exe", "revision.txt"}
        present = [i.filename for i in kit.infolist() if not i.is_dir()]
        require(len({n.casefold() for n in present}) == len(present), "Duplicate file names")
        require(set(present) == expected, "Unexpected or missing files: "+str(set(present)^expected))
        require(kit.testzip() is None, "CRC error")
        require(kit.read("revision.txt").decode("ascii").strip() == version, "Version mismatch")
        for name in sorted(required):
            require(kit.read(name) == reference.read(name), "Changed source: "+name)
        result["source_files"] = len(required)
        result["launcher_sha256"] = digest(kit.read("TrashCanLauncher.exe"))
        result["tools"] = {}
        for name, sha in sorted(manifest.items()):
            content = kit.read("tools/"+name)
            require(digest(content) == sha, "Unpinned dependency: "+name)
            with zipfile.ZipFile(io.BytesIO(content)) as archive:
                require(archive.testzip() is None, "Dependency CRC error: "+name)
                names = archive.namelist()
                require(any(re.search("licen[cs]e|copying", n, re.I) for n in names),
                        "Check licence files in "+name)
                for entry in names:
                    require(not re.search(r"(^|/)(EBOOT(\..*)?|GOMI-REC|PARAM\.SFO|DATA_PACK|ppu_recomp_\d+\.cpp)$|\.(rap|rif|sdat|pkg|self|sprx|edat)$", entry, re.I),
                            "Review dependency content: "+entry)
                if name == "ps3recomp.zip":
                    for suffix in ("/LICENSE", "/CONTRIBUTORS.md", "/third_party/at3_standalone/COPYING.LGPLv2.1"):
                        require(any(n.endswith(suffix) for n in names), "Missing notice: "+suffix)
                result["tools"][name] = sha
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("version", help="Expected revision.txt text, without a leading v")
    args = parser.parse_args()
    print(json.dumps(check(args.zip, args.version), indent=2))
