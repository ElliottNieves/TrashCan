"""Check the selected 01.00 SPURS job table against the local manifest."""
import struct
import json
from pathlib import Path
import sys
from wrap_job import job_elf
from build_spu_workloads import fnv1a64

def check_table(data, jobs):
    # The getters at 0x6D148 and 0x6D170 index two arrays at guest
    # 0x6E1598 and 0x6E15FC. DMA reads round the image length up to 16.
    counts = struct.unpack_from('>25I', data, 0x6d1598)
    addresses = struct.unpack_from('>25I', data, 0x6d15fc)
    expected = sorted((addr-0x10000, (size+15)&~15)
                      for addr,size in zip(addresses, counts))
    named = sorted((int(loc,16), int(Path(key).stem.split('_')[-1]))
                   for key,loc in jobs.items())
    if expected != named:
        raise ValueError('SPURS job manifest differs from the selected 01.00 table')


def prepare(elf, out):
    data=elf.read_bytes()
    out.mkdir(exist_ok=True)
    jobs = json.loads(Path(__file__).with_name('jobs.json').read_text())
    check_table(data, jobs)
    for name, offset in jobs.items():
        _, fingerprint, size=Path(name).stem.split('_')
        start=int(offset,16)
        job=data[start:start+int(size)]
        if len(job)!=int(size) or fnv1a64(job)!=int(fingerprint,16):
            raise ValueError(f'Wrong input for {name}')
        path=out/name
        for target,content in [(path,job),(path.with_suffix('.elf'),job_elf(job))]:
            if not target.exists():
                target.write_bytes(content)
            elif target.read_bytes()!=content:
                raise ValueError(f'Unexpected job contents in {target}')
        print(path.with_suffix('.elf').as_posix())

if __name__=='__main__':
    prepare(Path(sys.argv[1]),Path(sys.argv[2]))
