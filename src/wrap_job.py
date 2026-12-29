"""Build local ELF metadata without modifying the job load image."""
import hashlib
import struct
import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'ps3recomp/tools'))
from wrap_spu_elf import wrap

def job_elf(data):
    end=data.find(b'\n_exit()')
    # prepare_jobs has checked size and fingerprint against the job table.
    if end<128 or end%16:
        raise ValueError("Unknown job boundary")
    # Entry stub branches from 0x1c to 0x78 over padding at 0x20..2f.
    # Keep the entire PT_LOAD for dispatch matching and LS constants.
    buf=bytearray(wrap(data,base=0,entry=0))
    sh=struct.unpack_from('>I',buf,32)[0]
    off=struct.unpack_from('>I',buf,sh+40+16)[0]
    assert sh+120==len(buf) and buf[off:off+len(data)]==data
    buf.extend(buf[sh+40:sh+80])
    struct.pack_into('>H',buf,48,4)
    struct.pack_into('>I',buf,sh+40+20,32)
    struct.pack_into('>III',buf,sh+120+12,48,off+48,end-48)
    return buf

if __name__=='__main__':
    Path(sys.argv[2]).write_bytes(job_elf(Path(sys.argv[1]).read_bytes()))

