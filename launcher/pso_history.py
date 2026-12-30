"""Learn validated pipeline descriptions from previous interactive runs only.

The renderer checks the actual pipeline and input layout before every reuse.
Only identifiers and fixed-length render-state fields enter the local bank.
"""
from pathlib import Path
import re
import struct
import sys
import tempfile

from pso_warm import LIMIT, RECORD, pack, read_bank, validate

US = "NPUA80247"
EDITIONS = (US, "NPEA00122", "NPJA00042", "NPHA80058")
SCAN_BYTES = 16 * 1024 * 1024
BLOCK_BYTES = 256 * 1024


def rows(path):
    try:
        if not path.is_symlink():
            return read_bank(path)
    except (OSError, ValueError):
        pass
    return []


def recipe_lines(stream):
    # Search in blocks rather than asking Windows for the file position
    # after every trace line. Include the preceding LF in the match so a
    # split record can be reassembled without accepting a mid-line prefix.
    tail = b"\n"
    remaining = SCAN_BYTES
    while remaining:
        chunk = stream.read(min(remaining, BLOCK_BYTES))
        if not chunk:
            break
        remaining -= len(chunk)
        data = tail + chunk
        last = data.rfind(b"\n")
        # An overlong or torn line cannot be a complete, bounded recipe.
        tail = data[last:] if last >= 0 and len(data) - last <= 4096 else b""
        if last < 0:
            continue
        pos = 0
        while (start := data.find(b"\n[tp-pso-record] v1 ", pos, last)) >= 0:
            pos = start + 1
            end = data.find(b"\n", pos, pos + 4096)
            if end >= 0:
                yield data[pos:end]


def collect(log):
    settings = log.with_suffix(".settings")
    if log.is_symlink() or settings.is_symlink() or settings.stat().st_size > 65536:
        return
    if b"result=interactive" not in settings.read_bytes().replace(b"\0",b"").split():
        return
    with log.open("rb") as f:
        for line in recipe_lines(f):
            match = RECORD.fullmatch(line.decode("ascii", "replace").rstrip())
            if not match:
                continue
            try:
                yield validate(struct.pack("<Q",int(match[3],16)) + bytes.fromhex(match[4]))
            except ValueError:
                continue


def update(local, edition=US):
    if edition not in EDITIONS:
        raise ValueError("Unknown pipeline history edition")
    # Keep the original US filename and the shared, user-supplied bank.
    manual = rows(local/"play-pipelines.bin")
    suffix = "" if edition == US else "-"+edition
    dest = local/f"learned-pipelines{suffix}.bin"
    previous = rows(dest)
    selected = dict.fromkeys(manual + previous)
    run = local/edition/"run"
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
    if not new or new == previous or (not previous and new == manual):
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
    print(update(Path(__file__).resolve().parents[1]/".local", *sys.argv[1:]))

