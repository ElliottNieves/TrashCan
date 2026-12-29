"""Collect validated private PSO recipes. By default select only the first
Warning texture upload frame in each diagnostic. No shader or texture data is
copied. Use --first and --last for a deliberately broader guest request range.
"""
from argparse import ArgumentParser
from pathlib import Path
import re
import struct

RECORD = re.compile(r"^\[tp-pso-record\] v1 (\d+) (\d+) ([0-9a-f]{16}) ([0-9a-f]{320})$")
WARNING = re.compile(r"^\[tp-art\] replaced id=6a05612c8a93885e4613dd9a5b01a21bd65ed3aa23a44d46673584c2c0b56261 frame=(\d+)\b")
HEADER = b'TPPSO01\0'
LIMIT = 96


def check(body):
    h = 1469598103934665603
    for b in body:
        h = ((h ^ b) * 1099511628211) & ((1 << 64) - 1)
    return h


def validate(row):
    if len(row) != 168 or struct.unpack_from('<Q', row)[0] != check(row[8:]):
        raise ValueError("Invalid PSO recipe length or checksum")
    _, _, nv, np, mask, packed, *state = struct.unpack_from('<QQ4I32I', row, 8)
    if not (0 < nv <= 262144 and 0 < np <= 262144 and mask <= 0xffff and packed <= 1 and
            1 <= state[19] <= 4 and all(state[i] <= 1 for i in (4, 11, 12, 14, 18, 20, 21))):
        raise ValueError("Unsupported PSO recipe")
    return row


def read_bank(path):
    if not 12 < path.stat().st_size <= 12 + 168 * LIMIT:
        raise ValueError("Invalid PSO bank size")
    data = path.read_bytes()
    if data[:8] != HEADER or 12 + 168 * struct.unpack_from('<I', data, 8)[0] != len(data):
        raise ValueError("Invalid PSO bank header")
    return [validate(data[i:i + 168]) for i in range(12, len(data), 168)]


def read_log(path, first=None, last=None):
    log = path / 'game.err' if path.is_dir() else path
    warning = None
    records = []
    with log.open(encoding='utf-8', errors='replace') as f:
        for line in f:
            if warning is None and (m := WARNING.match(line)):
                warning = int(m[1])
            if line.startswith('[tp-pso-record]'):
                m = RECORD.fullmatch(line.strip())
                if not m:
                    raise ValueError(f"Invalid or partial PSO record in {log}")
                row = struct.pack('<Q', int(m[3], 16)) + bytes.fromhex(m[4])
                records.append((int(m[1]), int(m[2]), validate(row)))
    if first is None:
        chosen = [r for r in records if r[1] == warning]
    else:
        chosen = [r for r in records if first <= r[0] <= last]
    print(f'{log.parent.name} records={len(records)} warning_frame={warning} selected={len(chosen)} '
          f'requests={sorted({r[0] for r in chosen})}')
    return [r[2] for r in chosen]


def pack(rows):
    rows = list(dict.fromkeys(rows))
    if not 0 < len(rows) <= LIMIT:
        raise ValueError(f'Expected 1 to {LIMIT} unique recipes, got {len(rows)}')
    return HEADER + struct.pack('<I', len(rows)) + b''.join(validate(r) for r in rows)


def main():
    p = ArgumentParser(description=__doc__)
    p.add_argument('logs', type=Path, nargs='+', help='Benchmark folders or game.err files')
    p.add_argument('--first', type=int)
    p.add_argument('--last', type=int)
    p.add_argument('--merge', type=Path, help='Include an existing verified bank in the new output')
    p.add_argument('-o', '--output', type=Path, help='New bank. Omit for a read-only diagnostic')
    args = p.parse_args()
    if (args.first is None) != (args.last is None) or (
            args.first is not None and not 0 <= args.first <= args.last):
        p.error('Supply both --first and --last in increasing order')
    rows = []
    for log in args.logs:
        rows.extend(read_log(log, args.first, args.last))
    if not rows:
        p.error("No selected records. Verify TP_PSO_RECORD=1 and the Warning upload or request range")
    if args.merge:
        rows.extend(read_bank(args.merge))
    data = pack(rows)
    print(f'unique={len(set(rows))} bytes={len(data)}')
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open('xb') as out:
            out.write(data)
        if read_bank(args.output) != list(dict.fromkeys(rows)):
            raise ValueError('Verification failed')
        print(f'verified {args.output}')


if __name__ == '__main__':
    main()
