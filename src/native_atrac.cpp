// Native MultiStream adapter. The verified mixer supplies ATRAC3 packets and
// consumes a big-endian planar PCM window with 50 percent overlap. Each stream
// needs its own overlap and synthesis history, including duplicate sound cues.
#include "at3_decoders.h"
#include "audio_volume.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <xmmintrin.h>

namespace {
#include "tp_audio_groups.inc"
constexpr unsigned Frame = 1024;
constexpr unsigned Stride = 4096;
constexpr unsigned MaxChannels = 2;
constexpr unsigned MaxVoices = 64;

enum class Group { Unknown, Music, Effects };

// A voice ID can be reused for an unrelated cue. Look up the actual packet
// using the same eight little-endian words as audio_groups.py at setup.
Group packet_group(const uint8_t* data,unsigned bytes) {
    if (bytes!=304) return Group::Unknown;
    uint64_t key=14695981039346656037ull;
    for (unsigned offset:{0u,16u,48u,80u,152u,168u,200u,232u}) {
        uint64_t word;
        memcpy(&word,data+offset,sizeof word);
        key=(key^word)*1099511628211ull;
    }
    const uint32_t id=uint32_t(key ^ (key>>32));
    if (std::binary_search(std::begin(tp_effects_packets),std::end(tp_effects_packets),id))
        return Group::Effects;
    if (std::binary_search(std::begin(tp_music_packets),std::end(tp_music_packets),id))
        return Group::Music;
    return Group::Unknown;
}

void trace_group(Group group) {
    static thread_local bool reported[3]={};
    if (reported[unsigned(group)]) return;
    reported[unsigned(group)]=true;
    if (std::getenv("TP_AUDIO_CHECK")) {
        const char* names[]={"unmatched","music","effects"};
        fprintf(stderr,"[tp-volume] %s packet\n",names[unsigned(group)]);
    }
}

uint32_t get32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
void put32(uint8_t* p, uint32_t v) {
    p[0]=uint8_t(v>>24); p[1]=uint8_t(v>>16); p[2]=uint8_t(v>>8); p[3]=uint8_t(v);
}
void put16(uint8_t* p, int v) {
    p[0]=uint8_t(unsigned(v)>>8); p[1]=uint8_t(v);
}
struct RoundingScope {
    unsigned saved = _mm_getcsr();
    RoundingScope() { _mm_setcsr((saved & ~_MM_ROUND_MASK) | _MM_ROUND_NEAREST); }
    ~RoundingScope() { _mm_setcsr(saved); }
};

struct Voice {
    ATRAC3Context* decoder = nullptr;
    uint32_t id = 0;
    unsigned channels = 0, mode = 0;
    uint64_t used = 0;
    Group group=Group::Unknown;
    int level=-1;
    int16_t pcm[MaxChannels][Frame] = {};
    ~Voice() { close(); }
    void close() {
        if (decoder) atrac3_free(decoder);
        decoder = nullptr;
        used = 0;
    }
    bool open(uint32_t key, unsigned ch, unsigned format, int bytes) {
        close();
        id=key; channels=ch; mode=format;
        group=Group::Unknown;
        level=-1;
        memset(pcm,0,sizeof pcm);
        // WAV-style parameters for the standalone FFmpeg ATRAC3 decoder.
        uint8_t joint = format == 4;
        uint8_t info[14] = {1,0,0,0,0,0,joint,0,joint,0,1,0,0,0};
        decoder = atrac3_alloc(ch,&bytes,info,sizeof info);
        return decoder != nullptr;
    }
    bool decode(const uint8_t* data, unsigned bytes) {
        // The mixer submits an empty packet when draining the final window.
        memset(pcm,0,sizeof pcm);
        if (!std::any_of(data,data+bytes,[](uint8_t b){return b!=0;})) return true;
        alignas(32) uint8_t packet[2*192 + 64] = {};
        memcpy(packet,data,bytes);
        alignas(32) float samples[MaxChannels][Frame] = {};
        float* planes[2]={samples[0],samples[1]};
        int n=0;
        if (atrac3_decode_frame(decoder,planes,&n,packet,bytes) != int(bytes) || n != Frame)
            return false;
        group=packet_group(data,bytes);
        trace_group(group);
        for (unsigned c=0;c<channels;c++) {
            for (unsigned i=0;i<Frame;i++) {
                // The original mixer expects the opposite polarity.
                float v = samples[c][i] * -32768.0f;
                v = std::min(32767.0f,std::max(-32768.0f,v));
                pcm[c][i]=int16_t(_mm_cvtss_si32(_mm_set_ss(v)));
            }
        }
        return true;
    }
    void apply_volume(uint8_t* output,unsigned samples) {
        // Keep undecoded, unknown and newly added formats at unity. The
        // master fader still covers them at the host output.
        if (group==Group::Unknown) return;
        const unsigned levels=tp_audio_volumes();
        const int target=int(group==Group::Music ? tp_music_volume(levels) : tp_effects_volume(levels));
        const int start=level<0 ? target : level;
        level=target;
        if (start==100 && target==100) return;
        // Scale only this output copy, never the decoder's overlap state.
        // Finish a live edit in the first half so the repeated second half
        // and the resampler's four lookahead samples all see the new gain.
        const int first=(start*65536+50)/100, last=(target*65536+50)/100;
        const int ramp=start==target ? 0 : int(samples/2);
        for (unsigned c=0;c<channels;c++) {
            uint8_t* p=output+Stride*c;
            if (!first && !last) {
                memset(p,0,(samples+4)*2);
                continue;
            }
            for (int i=0;i<int(samples)+4;i++,p+=2) {
                int gain=i<ramp ? first+(last-first)*(i+1)/ramp : last;
                int product=int16_t((p[0]<<8)|p[1])*gain;
                put16(p,(product+32768-(product<0))>>16);
            }
        }
    }
};

struct Bank {
    Voice voices[MaxVoices];
    uint64_t clock=0;
    unsigned errors=0;
    Voice* find(uint32_t key,unsigned channels,unsigned format,int bytes,bool reset) {
        Voice* slot=voices;
        for (Voice& voice:voices) {
            if (voice.used && voice.id==key) { slot=&voice; break; }
            if (voice.used<slot->used) slot=&voice;
        }
        if (!slot->used || slot->id!=key || reset || slot->channels!=channels || slot->mode!=format)
            if (!slot->open(key,channels,format,bytes)) return nullptr;
        slot->used=++clock;
        return slot;
    }
    void error(unsigned mode,unsigned channels,unsigned pos,unsigned samples) {
        if (++errors<=4)
            fprintf(stderr,"[native-audio] packet error mode=%u channels=%u cursor=%u window=%u\n",
                    mode,channels,pos,samples);
    }
};
thread_local Bank bank;
}

// The task is serviced on its dedicated mixer thread. Receive only the local
// store and window length. All event flags, mixing, routing and playback stay
// under the control of the original translated task.
extern "C" void tp_native_atrac(uint8_t* ls, unsigned samples) {
#ifdef TP_EASTERN_RELEASE
    const uint8_t* input=ls+0x12a00;
    uint8_t* output=ls+0x1aa00;
    uint8_t* state=ls+0x3cad0;
    const uint32_t key=get32(ls+0x2ebb4);
    const unsigned mode=get32(ls+0x2ee50);
    const unsigned channels=ls[0x2eba1];
#else
    const uint8_t* input=ls+0x13100;
    uint8_t* output=ls+0x1b100;
    uint8_t* state=ls+0x3c8d0;
    const uint32_t key=get32(ls+0x2f2b4);
    const unsigned mode=get32(ls+0x2f550);
    const unsigned channels=ls[0x2f2a1];
#endif
    const unsigned width=mode==5 ? 152 : mode==6 ? 192 : mode==4 ? 96 : 0;
    const unsigned pos=get32(state);
    if (!width || channels<1 || channels>MaxChannels || (mode==4 && channels!=2) ||
        pos>Frame || samples<2 || samples>Frame || (samples&1)) {
        bank.error(mode,channels,pos,samples);
        memset(output,0,MaxChannels*Stride);
        return;
    }
    RoundingScope scope;
    const unsigned bytes=width*channels;
    Voice* voice=bank.find(key,channels,mode,bytes,pos==Frame);
    if (!voice) {
        bank.error(mode,channels,pos,samples);
        memset(output,0,MaxChannels*Stride);
        return;
    }
    if (bank.clock==1) fprintf(stderr,"[native-audio] ATRAC3 mixer active, %u channels, %u bytes per frame\n",channels,bytes);
    unsigned cursor=pos;
    for (unsigned i=0;i<samples;i++) {
        if (cursor==Frame) {
            if (!voice->decode(input,bytes)) bank.error(mode,channels,pos,samples);
            cursor=0;
        }
        for (unsigned c=0;c<channels;c++)
            put16(output+Stride*c+2*i,voice->pcm[c][cursor]);
        ++cursor;
    }
    // Four extrapolated samples supply the original mixer's resampling filter.
    for (unsigned c=0;c<channels;c++) {
        uint8_t* end=output+Stride*c+2*samples;
        int last=int16_t((end[-2]<<8)|end[-1]);
        int diff=last-int16_t((end[-4]<<8)|end[-3]);
        for (int j=1;j<=4;j++) put16(end+2*(j-1),last+diff*j);
    }
    voice->apply_volume(output,samples);
    put32(state,(pos+samples/2)%Frame);
    put32(state+4,channels);
    put32(state+8,width);
}
