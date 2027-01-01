"""Recover the sound-bank category discarded before the mixer sees a packet."""
from pathlib import Path
import struct
import sys

# Sample the same four words from each 152-byte channel as native_atrac.cpp.
# Classifying all packet positions also covers loops and mid-track seeks.
PACKET = struct.Struct("<" + "Q8xQ24xQ24xQ64x" * 2)


def packet_key(words):
    key = 14695981039346656037
    for word in words:
        key = ((key ^ word) * 1099511628211) & 0xffffffffffffffff
    return (key ^ (key >> 32)) & 0xffffffff


def read_bank(data, music, effects):
    if len(data) < 16:
        raise ValueError("Missing sound-bank header")
    count, = struct.unpack_from("<I", data)
    pos = 16
    for _ in range(count):
        if pos + 144 + 64 > len(data):
            raise ValueError("Truncated sound-bank entry")
        category = data[pos:pos+64].split(b"\0", 1)[0]
        size, = struct.unpack_from("<I", data, pos + 132)
        pos += 144
        mode, channels, length = struct.unpack_from(">III", data, pos + 4)
        if (data[pos:pos+3] != b"MSF" or mode != 5 or channels != 2 or
                size != length + 64 or length % PACKET.size or pos + size > len(data)):
            raise ValueError("Unexpected MultiStream sound format")
        keys = music if category.startswith(b"RES_SND_S_BGM_") else effects
        packets = memoryview(data)[pos+64:pos+size]
        keys.update(map(packet_key, PACKET.iter_unpack(packets)))
        pos += size
    if pos != len(data):
        raise ValueError("Unexpected sound-bank length")


def generate(usrdir, output):
    music, effects = set(), set()
    for bank in sorted(usrdir.rglob("*_Snd.sdat")):
        try:
            read_bank(bank.read_bytes(), music, effects)
        except ValueError as error:
            raise ValueError(f"{bank.name}: {error}") from error
    if not music or not effects:
        raise ValueError("No complete music and effects banks in USRDIR")
    if music & effects:
        raise ValueError("Ambiguous music and effects packet keys")
    lines = ["// Generated locally by audio_groups.py. No audio samples."]
    for name, group in (("music", music), ("effects", effects)):
        lines.append(f"static constexpr uint32_t tp_{name}_packets[] = {{")
        keys = sorted(group)
        for i in range(0, len(keys), 8):
            lines.append("    " + "".join(f"0x{k:08x}u," for k in keys[i:i+8]))
        lines.append("};")
    raw = ("\n".join(lines) + "\n").encode("ascii")
    if not output.is_file() or output.read_bytes() != raw:
        output.write_bytes(raw)
    return len(music), len(effects)


if __name__ == "__main__":
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
