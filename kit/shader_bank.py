"""Seed the existing private HLSL bank from the verified base executable."""
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile


# The first playable scene also requests this program with full-width
# exports to two colour targets. The Cg header describes only its half
# export. Generate both from the supplied copy. Never change the live key.
DUAL_EXPORT_PROGRAM = "5fd67f98323d617d7aec2b695c60df48ed5aec6b51b28621eff4c58cc20f0a7a"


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
                    if half and hashlib.sha256(body).hexdigest() == DUAL_EXPORT_PROGRAM:
                        yield b"P", 0x40, body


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
        return files
    except (OSError, subprocess.SubprocessError, ValueError) as exc:
        print(f"Shader preparation skipped ({exc}). New shaders will compile during play.", flush=True)
        return {}


# ps3recomp shader_disk_cache_header v2. The live renderer still matches
# the entire translated program before using an entry, regardless of name.
HEADER = struct.Struct("<6IQ")
MAX_CODE = 4 << 20


def cache_header(name, source, size):
    return HEADER.pack(0x43535A59, 2, ord(name[0]), len(source), size, 0, int(name[2:18], 16))


def cached(path, name, source):
    try:
        size = path.stat().st_size - HEADER.size - len(source)
        if not 32 <= size <= MAX_CODE:
            return False
        with path.open("rb") as stream:
            if (stream.read(HEADER.size) != cache_header(name, source, size)
                    or stream.read(len(source)) != source):
                return False
            code = stream.read(32)
            return (len(code) == 32 and code[:4] == b"DXBC"
                    and int.from_bytes(code[24:28], "little") == size)
    except OSError:
        return False


def compile_missing(root, local, files):
    """Populate only the current verified base's entries during the native build."""
    if not files:
        return
    cache = local/"run/scratch/rsx_shader_cache_v2"
    try:
        missing = [(name, src, cache/(name[:-5]+".bin")) for name, src in files.items()]
        missing = [(n, s, p) for n, s, p in missing if not cached(p, n, s)]
        if not missing:
            return
        cache.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=cache) as tmp:
            exe = Path(tmp)/"compile.exe"
            subprocess.run([root/".tools/mingw/bin/clang.exe", "-O1", "-std=c11",
                            Path(__file__).with_name("shader_compile.c"), "-o", exe],
                           check=True, timeout=60)
            inputs = b"".join(struct.pack("<BI", ord(name[0]), len(src))+src
                              for name, src, _ in missing)
            output = subprocess.check_output([exe], input=inputs, timeout=90)
            pos = count = 0
            for name, src, target in missing:
                if pos + 4 > len(output):
                    raise ValueError("Incomplete shader compiler output")
                size, = struct.unpack_from("<I", output, pos)
                pos += 4
                if not size:
                    continue
                if size > MAX_CODE or pos + size > len(output):
                    raise ValueError("Invalid shader compiler output")
                scratch = Path(tmp)/"new.bin"
                scratch.write_bytes(cache_header(name, src, size)+src+output[pos:pos+size])
                pos += size
                if not cached(scratch, name, src):
                    raise ValueError("Invalid shader bytecode")
                os.replace(scratch, target)
                count += 1
            print(f"Compiled {count} of {len(missing)} uncached graphics shaders", flush=True)
    except (OSError, subprocess.SubprocessError, ValueError) as exc:
        print(f"Shader compilation deferred to game startup ({exc}).", flush=True)
