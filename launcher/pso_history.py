"""Learn validated pipeline descriptions from previous interactive runs only.

The renderer checks the actual pipeline and input layout before every reuse.
Only identifiers and fixed-length render-state fields enter the local bank.
"""
from pathlib import Path
import re
import struct
import tempfile

from pso_warm import LIMIT, RECORD, pack, read_bank, validate


def rows(path):
    try:
        if not path.is_symlink():
            return read_bank(path)
    except (OSError, ValueError):
        pass
    return []


def collect(log):
    settings = log.with_suffix(".settings")
    if log.is_symlink() or settings.is_symlink() or settings.stat().st_size > 65536:
        return
    if b" result=interactive" not in settings.read_bytes().replace(b"\0",b""):
        return
    # Bound work even for a long session. Ignore torn final lines.
    with log.open("rb") as f:
        while f.tell() < 16*1024*1024:
            line = f.readline(4096)
            if not line:
                break
            if not line.startswith(b"[tp-pso-record] v1 ") or not line.endswith(b"\n"):
                continue
            match = RECORD.fullmatch(line.decode("ascii", "replace").rstrip())
            if not match:
                continue
            try:
                yield validate(struct.pack("<Q",int(match[3],16)) + bytes.fromhex(match[4]))
            except ValueError:
                continue


def update(local):
    manual = local/"play-pipelines.bin"
    dest = local/"learned-pipelines.bin"
    previous = rows(dest)
    selected = dict.fromkeys(rows(manual) + previous)
    run = local/"NPUA80247/run"
    recent = sorted((p for p in run.glob("*.err") if re.fullmatch(
        r"\d{8}-\d{6}-\d{3}\.err",p.name)),reverse=True)[:3]
    for log in recent:
        if len(selected) >= LIMIT:
            break
        try:
            for row in collect(log):
                selected[row] = None
                if len(selected) >= LIMIT:
                    break
        except OSError:
            continue
    new = list(selected)[:LIMIT]
    if not new or new == previous or (not previous and new == rows(manual)):
        return len(new)
    buf = pack(new)
    with tempfile.NamedTemporaryFile(dir=local,delete=False) as f:
        temp = Path(f.name)
        f.write(buf)
    try:
        if read_bank(temp) != new:
            raise ValueError("Failed to verify local pipeline file")
        temp.replace(dest)
    finally:
        temp.unlink(missing_ok=True)
    return len(new)


if __name__ == "__main__":
    print(update(Path(__file__).resolve().parents[1]/".local"))

