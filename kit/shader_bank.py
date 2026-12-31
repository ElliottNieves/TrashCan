"""Seed the existing private HLSL bank from the verified base executable."""
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def programs(data):
    # Big-endian Cg revision 6. Require a complete header, parameter table,
    # program descriptor and instruction range, even on a verified input.
    for profile in (7003, 7004):
        tag = struct.pack(">2I", profile, 6)
        for match in re.finditer(re.escape(tag), data):
            i = match.start()
            if i % 4 or i + 32 > len(data):
                continue
            total, count, params, desc, size, code = struct.unpack_from(">6I", data, i+8)
            if (params != 32 or not 0 < count <= 64 or desc < params + count*4 or
                    desc+24 > code or not 0 < size <= 8192 or size % 16 or
                    code+size != total or i+total > len(data)):
                continue
            body = data[i+code:i+total]
            if profile == 7003:
                # Match the word order after the guest's FIFO uploads.
                body = b"".join(body[j:j+4][::-1] for j in range(0,size,4))
                yield b"V", 0, body
            else:
                half, depth = data[i+desc+19:i+desc+21]
                if half <= 1 and not depth:
                    yield b"P", 0 if half else 0x40, body


def translate(root, records):
    # Link the kit's pinned ps3recomp translators, with the same compact
    # vertex inputs and buffered fragment constants used by the live path.
    video = root/"ps3recomp/libs/video"
    with tempfile.TemporaryDirectory(dir=root/"build-probe") as work:
        helper = Path(work)/"translate.exe"
        subprocess.run([root/".tools/mingw/bin/clang.exe", "-O1", "-std=c11", "-Wno-comment",
                        "-I", root/"ps3recomp/include", "-I", video,
                        Path(__file__).with_suffix(".c"), video/"rsx_vp_decompiler.c",
                        video/"rsx_fp_decompiler.c", "-o", helper], check=True, timeout=60)
        payload = b"".join(struct.pack("<cBI", stage, ctrl, len(body))+body
                           for stage, ctrl, body in records)
        return subprocess.check_output([helper], input=payload, timeout=30)


def sources(records, output):
    result = {}
    pos = 0
    for stage, _, _ in records:
        if pos+4 > len(output):
            raise ValueError("Incomplete shader translation")
        n, = struct.unpack_from("<I", output, pos)
        pos += 4
        if not n:
            continue  # Unrecognised variant, leave it to the live renderer.
        source = output[pos:pos+n]
        if n >= 262144 or len(source) != n or b"\0" in source:
            raise ValueError("Invalid shader translation")
        pos += n
        # The normal startup reader checks this name and the full source.
        key = 1469598103934665603
        for byte in source:
            key = ((key ^ byte) * 1099511628211) & 0xffffffffffffffff
        name = f"{stage.decode()}_{key:016X}_{n:08X}.hlsl"
        if result.setdefault(name, source) != source:
            raise ValueError("Ambiguous shader name")
    if pos != len(output):
        raise ValueError("Unexpected shader translator output")
    return result


def seed(root, local, elf, expected):
    data = elf.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError("Executable changed during shader preparation.")
    print("Preparing graphics shaders", flush=True)
    try:
        records = list(dict.fromkeys(programs(data)))
        if not 1 <= len(records) <= 256:
            raise ValueError("Unrecognised program inventory")
        (root/"build-probe").mkdir(exist_ok=True)
        bank = local/"shader-bank-v2"
        bank.mkdir(exist_ok=True)
        files = sources(records, translate(root, records))
        # Never clear previously encountered runtime variants on a repair.
        with tempfile.TemporaryDirectory(dir=bank) as temp:
            for name, source in files.items():
                target = bank/name
                if target.is_file() and target.read_bytes() == source:
                    continue
                scratch = Path(temp)/name
                scratch.write_bytes(source)
                os.replace(scratch, target)
        print(f"Prepared {len(files)} graphics shaders", flush=True)
    except (OSError, subprocess.SubprocessError, ValueError) as exc:
        print(f"Shader preparation skipped ({exc}). New shaders will compile during play.", flush=True)
