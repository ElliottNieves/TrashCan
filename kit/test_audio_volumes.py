"""Exercise both sound paths with synthetic banks and a deterministic decoder."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"
sys.path.insert(0, str(ROOT/"src"))
import audio_groups
sys.path.pop(0)


def cue(category, seed):
    # The stub decoder uses constant PCM. Only packet identity varies.
    packet = bytes((seed + 13*i) & 255 for i in range(304))
    msf = struct.pack(">4sIII48x", b"MSFC", 5, 2, len(packet))
    return struct.pack("<64s68xI8x", category, len(msf)+len(packet)) + msf + packet


def bank(*entries):
    return struct.pack("<I12x", len(entries)) + b"".join(entries)


class AudioVolumes(unittest.TestCase):
    def test_reject_bad_or_ambiguous_banks(self):
        music = cue(b"RES_SND_S_BGM_title", 1)
        effects = cue(b"SND_CRASH", 1)
        with self.assertRaises(ValueError):
            audio_groups.read_bank(bank(music)[:-1], set(), set())
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            (folder/"Menu_Snd.sdat").write_bytes(bank(music, effects))
            with self.assertRaisesRegex(ValueError, "Ambiguous"):
                audio_groups.generate(folder, folder/"tp_audio_groups.inc")

    @unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires Windows kit tools")
    def test_controls_and_both_mixer_layouts(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            music = cue(b"RES_SND_S_BGM_menu", 1)
            effects = cue(b"RES_SND_S_CONTROL", 2)
            (folder/"Menu_Snd.sdat").write_bytes(bank(music, effects, music))
            output = folder/"tp_audio_groups.inc"
            self.assertEqual(audio_groups.generate(folder, output), (1, 1))
            source = folder/"test.cpp"
            source.write_text(FIXTURE, encoding="ascii")
            obj, exe = folder/"volume.o", folder/"test.exe"
            flags = ["-Wall", "-Werror", "-O2"]
            subprocess.run([CC, "-std=c11", *flags, "-c", ROOT/"src/audio_volume.c",
                            "-o", obj], check=True)
            env = os.environ.copy()
            for key in ("TP_MASTER_VOLUME", "TP_MUSIC_VOLUME", "TP_EFFECTS_VOLUME"):
                env.pop(key, None)
            for variant in ([], ["-DTP_EASTERN_RELEASE"]):
                subprocess.run([CC.with_name("clang++.exe"), "-std=c++17", *flags, *variant,
                                "-I", ROOT/"src", "-I", folder,
                                "-I", ROOT/"ps3recomp/third_party/at3_standalone",
                                source, obj, "-o", exe], check=True)
                for values, expected in [
                        ({}, (100, 100, 100)),
                        (dict(TP_MASTER_VOLUME="0", TP_MUSIC_VOLUME="73",
                              TP_EFFECTS_VOLUME="4"), (0, 73, 4)),
                        (dict(TP_MASTER_VOLUME="6x", TP_MUSIC_VOLUME="-1",
                              TP_EFFECTS_VOLUME="99999999999"), (100, 100, 100))]:
                    subprocess.run([exe, *map(str, expected)], check=True, timeout=4,
                                   env={**env, **values})


FIXTURE = r"""
#include <cassert>
#include "native_atrac.cpp"

struct ATRAC3Context {};
static ATRAC3Context decoder;
static unsigned calls;
ATRAC3Context* atrac3_alloc(int,int*,const uint8_t*,int) {return &decoder;}
void atrac3_free(ATRAC3Context*) {}
int atrac3_decode_frame(ATRAC3Context*,float* out[2],int* n,const uint8_t*,int bytes) {
    ++calls;
    *n=1024;
    std::fill_n(out[0],1024,-0.25f);
    std::fill_n(out[1],1024,0.125f);
    return bytes;
}

static uint8_t ls[0x40000];
#ifdef TP_EASTERN_RELEASE
constexpr unsigned input=0x12a00, output=0x1aa00, state=0x3cad0, mode=0x2ee50, channels=0x2eba1;
#else
constexpr unsigned input=0x13100, output=0x1b100, state=0x3c8d0, mode=0x2f550, channels=0x2f2a1;
#endif
void submit(int seed) {
    for (int i=0;i<304;i++) ls[input+i]=uint8_t(seed+13*i);
    tp_native_atrac(ls,1024);
}
int sample(int channel,int i) {
    const uint8_t* p=ls+output+channel*Stride+2*i;
    return int16_t((p[0]<<8)|p[1]);
}

int main(int argc,char** argv) {
    assert(argc==4);
    unsigned levels=tp_audio_volumes();
    assert((levels&255)==unsigned(atoi(argv[1])));
    assert(tp_music_volume(levels)==unsigned(atoi(argv[2])));
    assert(tp_effects_volume(levels)==unsigned(atoi(argv[3])));
    tp_audio_set_volumes(150,100,100);
    float pcm[]={1,-1,.5f,-.5f};
    float original[4];
    memcpy(original,pcm,sizeof pcm);
    tp_audio_master(pcm,2);
    assert(!memcmp(original,pcm,sizeof pcm));
    tp_audio_set_volumes(50,100,100);
    tp_audio_master(pcm,2);
    assert(pcm[0]==.75f && pcm[1]==-.75f && pcm[2]==.25f && pcm[3]==-.25f);
    tp_audio_set_volumes(-1,0,0);
    tp_audio_master(pcm,2);
    tp_audio_master(pcm,2);
    for (float x:pcm) assert(x==0);
    assert((tp_audio_volumes()&0xffffff)==0);

    tp_audio_set_volumes(100,100,25);
    put32(ls+mode,5);
    ls[channels]=2;
    put32(ls+state,1024);
    submit(1);
    for (int i=0;i<1028;i++) assert(sample(0,i)==8192 && sample(1,i)==-4096);
    assert(calls==1 && get32(ls+state)==512);
    tp_audio_set_volumes(100,0,25);
    submit(1);
    assert(sample(0,255)==4096 && sample(1,255)==-2048);
    for (int i=511;i<1028;i++) assert(!sample(0,i) && !sample(1,i));
    assert(calls==2 && !get32(ls+state));
    // Restore from the same decoded window without advancing the decoder.
    tp_audio_set_volumes(100,100,25);
    submit(1);
    assert(calls==2 && get32(ls+state)==512 && sample(0,512)==8192);
    put32(ls+state,1024); // reuse the same mixer ID for a different cue
    submit(2);
    assert(sample(0,0)==2048 && sample(1,1027)==-1024);
    put32(ls+state,1024);
    submit(3); // Unknown packet still plays at the game's own level.
    assert(sample(0,0)==8192 && sample(1,0)==-4096);
}
"""


if __name__ == "__main__":
    unittest.main()
