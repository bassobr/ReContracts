#pragma once
#include <cstdint>

// A synth voice (ZSoundBuffer, vtable 0x73a3f0, between the root 0x73a470 and the DirectSound/OpenAL/DieselPower
// backends; layout in re/sound-survey.md 1.6). Its helpers run on the synth worker thread 0x67bb40, which keeps
// Windows' default 53-bit precision control: x87 intermediates are doubles there, rounded to float only when stored.
#pragma pack(push, 1)
struct ZSoundBuffer {
    void* m_vtable;           // 0x00
    uint8_t m_04[4];
    uint8_t* m_synth;         // 0x08: its +0x946e is the listener
    uint32_t m_0c;            // 1
    uint32_t m_10;            // the stream's start cursor
    uint8_t m_14[4];
    uint32_t m_index;         // 0x18: in the synth's voices
    uint8_t m_touched;        // 0x1c
    uint8_t m_lowPass;        // 0x1d
    uint8_t m_starved;        // 0x1e: reply 0x1003 sent
    uint32_t m_state;         // 0x1f: 7
    uint32_t m_cursor;        // 0x23
    uint32_t m_previousCursor;  // 0x27
    uint8_t m_2b[4];
    int32_t m_filterMix;      // 0x2f: 0..0x7f, the unfiltered share
    uint8_t m_33;
    uint8_t* m_slot;          // 0x34: StreamSlot of a streamed voice
    uint32_t m_room;          // 0x38
    uint8_t m_3c[4];
    uint32_t m_priority;      // 0x40
    uint32_t m_mode3D;        // 0x44: 1 hardware 3D, 10 pan-emulated, else 2D
    uint32_t m_48;
    uint32_t m_params[7];     // 0x4c: from the play command's +0x34.. (+0x5c from +0x2c)
    uint8_t* m_sample;        // 0x68: the bank's sample record (+0xc rate)
    uint32_t m_id;            // 0x6c
    uint8_t m_70[4];
    uint32_t m_74, m_78, m_7c;
    uint32_t m_mode;          // 0x80: 1 static, 3 streamed
    uint8_t m_paused;         // 0x84
    uint8_t m_playing;        // 0x85
    uint8_t m_loop;           // 0x86
    uint8_t m_filled;         // 0x87
    uint8_t m_active;         // 0x88
    uint8_t m_firstFill;      // 0x89
    uint8_t m_adpcm[0x4028];  // 0x8a: ImaAdpcmState
    uint8_t m_halfFilled[2];  // 0x40b2
    int32_t m_halfSize;       // 0x40b4
    int32_t m_half;           // 0x40b8
    int32_t m_filtered[2];    // 0x40bc: the low-pass's last left/right output
    uint8_t m_40c4[0x2318];
    float m_volume;           // 0x63dc: percent

    int32_t CalcPan(uint8_t* command);                   // vf31 0x67c760: pan-emulated 3D; scales the command's volume
    void LowPass(int16_t* samples, int32_t bytes);        // 0x67cf40: 16-bit stereo, in place
    int32_t VolumeMb(int32_t unused);                     // 0x67d730: clamps m_volume to 0..100 first
    int32_t Frequency(int32_t pitch);                     // 0x67d7b0: the sample's rate shifted by pitch/1200

    // The root (vtable 0x73a470) under ZSoundBuffer and the backends:
    ZSoundBuffer* ConstructRoot(uint8_t* synth);          // 0x689a10
    void SetParamsRoot(const uint32_t* command);          // vf7 0x689f10 (ZSoundBuffer overrides it)
    uint8_t Slot8();                                      // vf8 0x689eb0: vf11(0)
    void StopRoot();                                      // vf9 0x689a90: reply 0x1002, inactive
    bool HasRecord(uint32_t);                             // vf11 0x689ec0
    void Update();                                        // vf15 0x689d80: cursors, first or stream fills
    void Free();                                          // vf16 0x689ae0
    void SetPaused(uint8_t paused);                       // vf18 0x689ed0: vf23 Pause / vf22 Resume on a change
    int32_t OtherHalf();                                  // vf19 0x689e10
    bool MarkHalfFilled();                                // vf20 0x689e20: this half or else the other
    bool CursorInHalf();                                  // vf21 0x689e70: (asserts first)
    // vf2 0x689b70: static or streamed (IMA ADPCM halves of whole blocks, Vorbis 0x40000, else 0x10000; a
    // stream slot from the streamer, both halves requested).
    bool CreateRoot(uint8_t* sample, uint32_t mode3D);

    // ZSoundBuffer (vtable 0x73a3f0):
    ZSoundBuffer* Construct(uint8_t* synth);              // 0x67c630: and its stream decoder
    void Destruct();                                      // 0x67c6b0
    bool Create(uint8_t* sample, uint32_t mode3D);        // vf2 0x67ca60: the low-pass history cleared
    void SetParams(const uint32_t* command);              // vf7 0x67c700: 2D/3D, volume, vf28, vf27
    void Stop();                                          // vf9 0x67ca30: and the decoder closed
    // vf12 0x67ca80: locks the (next half of the) device buffer (vf30), fills it from the sample (PCM copy, IMA
    // ADPCM decode, Vorbis through the decoder with the low-pass, streams through the slot; silence pads short
    // reads) and unlocks it (vf29). 0 when there is nothing to do or the decoder does not open.
    uint32_t Fill();
};
#pragma pack(pop)
static_assert(sizeof(ZSoundBuffer) == 0x63e0, "ZSoundBuffer layout");
