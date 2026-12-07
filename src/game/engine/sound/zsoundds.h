#pragma once
#include "engine/sound/zsoundbuffer.h"
#include "engine/sound/zsynth.h"
#include <cstdint>

struct IDirectSound8;
struct IDirectSoundBuffer;
struct IDirectSound3DBuffer;
struct IDirectSound3DListener;
struct IDirectSoundNotify;
struct IKsPropertySet;
struct IUnknown;

#pragma pack(push, 1)
// The DirectSound backend (the only one the game uses: OpenAL's and DieselPower's InitDevice fail). EAX 3.0 goes
// through IKsPropertySet on a buffer (Creative's property sets DSPROPSETID_EAX30_Listener/BufferProperties).

// An EAX property set on a DirectSound buffer (vtable 0x73b140): its IKsPropertySet.
struct EaxPropertySet {
    void* m_vtable;         // 0x00
    IKsPropertySet* m_set;  // 0x04

    EaxPropertySet* Construct();                      // 0x68e700
    void Destruct();                                  // 0x68e730: the set released (not cleared)
    uint32_t Attach(IUnknown* buffer, uint8_t reset);  // vf1 0x68e780: the buffer's IKsPropertySet; vf4 if `reset`
    void Commit();                                    // vf2 0x68ecf0: (nothing)
    bool IsSupported();                               // vf3 0x68e750: all listener parameters (room muted first)
};

// EAX 3.0 listener properties (0x70 bytes; ulFlags 0x3f).
struct EaxListenerProperties {
    uint32_t environment;
    float environmentSize, environmentDiffusion;
    int32_t room, roomHF, roomLF;
    float decayTime, decayHFRatio, decayLFRatio;
    int32_t reflections;
    float reflectionsDelay, reflectionsPan[3];
    int32_t reverb;
    float reverbDelay, reverbPan[3];
    float echoTime, echoDepth, modulationTime, modulationDepth, airAbsorptionHF, hfReference, lfReference, roomRolloff;
    uint32_t flags;
};
static_assert(sizeof(EaxListenerProperties) == 0x70, "EaxListenerProperties layout");

// The listener's EAX (vtable 0x73b154, 0xf4 bytes, on a dummy 3D buffer).
struct EaxListener : EaxPropertySet {
    IDirectSoundBuffer* m_dummy;     // 0x08: made by Init when no buffer is given
    uint32_t m_environment;          // 0x0c
    EaxListenerProperties m_props;   // 0x10
    uint32_t m_80;                   // Init: 1
    float m_84, m_88;                // Init: 1
    uint32_t m_8c, m_90;
    float m_94;
    float m_98;                      // Init: 1
    uint32_t m_9c;
    uint8_t m_a0[4];
    uint32_t m_a4, m_a8;
    uint8_t m_ac[0xc];
    uint32_t m_b8, m_bc;
    uint8_t m_c0[0x1c];
    uint32_t m_dc;
    uint8_t m_e0[8];
    uint32_t m_e8, m_ec;
    uint8_t m_f0[4];

    EaxListener* Construct();                        // 0x68e7c0
    void Destruct();                                 // 0x68e800: the dummy buffer released
    int32_t Commit();                                // vf2 0x68ea70: all parameters
    int32_t Reset();                                 // vf4 0x68e860: EAX's generic environment, deferred
    // vf5 0x68e920: on `buffer`, else on a dummy 3D buffer of `ds`; 0 when that or the property set fails.
    uint32_t Init(IDirectSound8* ds, IDirectSoundBuffer* buffer, uint8_t reset);
    uint32_t SetEnvironment(uint32_t environment);   // vf6 0x68eaa0
    bool SetEnvironmentSize(float size);             // vf7 0x68ead0: deferred
    uint32_t StoreEnvironment(uint32_t environment);  // vf8 0x68ea60: kept, then vf6
    // vf9 0x68eb70 / vf10 0x68eb00 (`this` unused): `value` unless it is more than `step` from `target`, then
    // target + step (above) or target - step (below).
    int32_t StepTo(int32_t value, int32_t target, int32_t step);
    double StepTo(float value, float target, float step);
};
static_assert(sizeof(EaxListener) == 0xf4, "EaxListener layout");

// A voice's EAX (vtable 0x73b180, 0x50 bytes): EAX 3.0 buffer properties (ulFlags 7).
struct EaxBuffer : EaxPropertySet {
    int32_t m_direct, m_directHF, m_room, m_roomHF;  // 0x08
    int32_t m_obstruction;                            // 0x18
    float m_obstructionLFRatio;                       // 0x1c
    int32_t m_occlusion;                              // 0x20
    float m_occlusionLFRatio, m_occlusionRoomRatio, m_occlusionDirectRatio;  // 0x24
    int32_t m_exclusion;                              // 0x30
    float m_exclusionLFRatio;                         // 0x34
    int32_t m_outsideVolumeHF;                        // 0x38
    float m_dopplerFactor, m_rolloffFactor, m_roomRolloffFactor, m_airAbsorptionFactor;  // 0x3c
    uint32_t m_flags;                                 // 0x4c

    EaxBuffer* Construct();   // 0x68ebe0
    void Destruct();          // 0x68ebb0
    int32_t Commit();         // vf2 0x68eca0: all parameters, deferred
    int32_t Reset();          // vf4 0x68ec20: EAX's defaults, deferred
};
static_assert(sizeof(EaxBuffer) == 0x50, "EaxBuffer layout");

// A DirectSound voice (_ZSoundBufferDS, vtable 0x73ae40, 0x63fd bytes).
struct ZSoundBufferDS : ZSoundBuffer {
    uint8_t m_63e0;
    uint32_t m_lastHalf;              // 0x63e1: the half the play cursor was in
    void* m_events[2];                // 0x63e5: half notifications (never armed)
    IDirectSoundNotify* m_notify;     // 0x63ed
    IDirectSoundBuffer* m_buffer;     // 0x63f1
    IDirectSound3DBuffer* m_buffer3D;  // 0x63f5
    EaxBuffer* m_eax;                 // 0x63f9

    ZSoundBufferDS* Construct(uint8_t* synth);   // 0x686b60
    void Destruct();                             // 0x686bc0
    bool HalfDone(uint32_t* offset);             // vf0 0x685b40: the play cursor moved to the other half
    bool Create(uint8_t* sample, uint32_t mode3D);  // vf2 0x685b80: a 16-bit buffer, 3D or pan, EAX on hardware
    void Start();                                // vf4 0x686dd0: from the start; streams loop
    void Restart(uint8_t loop);                  // vf6 0x686e40
    void Stop();                                 // vf9 0x686ea0
    ZSoundBufferDS* Duplicate();                 // vf10 0x6872f0: through 0x7c76f8 (never set: unused)
    uint32_t PlayCursor();                       // vf13 0x686d00
    void Free();                                 // vf16 0x686c70
    void Resume();                               // vf22 0x686ee0
    void Pause();                                // vf23 0x686ec0
    void Set3D(const uint8_t* command);          // vf25 0x687000: hardware 3D or pan-emulated
    void Set2D(const uint8_t* command);          // vf26 0x686f90: pan (+0x78)
    void SetVolumePitch(const uint8_t* command);  // vf27 0x686f20
    void ApplyRoomFx();                          // vf28 0x687190: the room's low-pass as EAX occlusion or volume
    void Unlock(void* a, uint32_t aSize, void* b, uint32_t bSize);  // vf29 0x686d90
    bool Lock(uint32_t offset, uint32_t bytes, void** a, uint32_t* aSize, void** b, uint32_t* bSize);  // vf30 0x686d40
};
static_assert(sizeof(ZSoundBufferDS) == 0x63fd, "ZSoundBufferDS layout");

// The listener: the root (vtable 0x73b02c) -> ZSoundListener (0x73b03c) -> DirectSound (0x73ae00, 0x54 bytes).
struct ZSoundListenerDS {
    void* m_vtable;                     // 0x00
    uint32_t m_04;
    uint8_t* m_synth;                   // 0x08
    uint32_t m_environment;             // 0x0c
    uint8_t m_10[4];
    float m_front[3];                   // 0x14
    float m_top[3];                     // 0x20
    float m_right[3];                   // 0x2c
    float m_position[3];                // 0x38
    IDirectSound3DListener* m_listener3D;  // 0x44
    IDirectSoundBuffer* m_primary;      // 0x48
    ZSoundBufferDS* m_dummy;            // 0x4c: the EAX listener's buffer
    EaxListener* m_eax;                 // 0x50

    ZSoundListenerDS* ConstructRoot();  // 0x688a80
    ZSoundListenerDS* ConstructBase();  // 0x688ae0
    ZSoundListenerDS* Construct();      // 0x686320
    void Destruct();                    // 0x686360
    bool Init();                        // vf4 0x6863d0: the primary buffer's 3D listener, EAX on a dummy voice
    void Release();                     // vf5 0x686550
    bool SetEnvironmentSize(float size);  // vf6 0x686830
    uint32_t SetEnvironment(uint32_t environment);  // vf7 0x686540
    void StoreEnvironment(uint32_t environment);     // vf8 0x686850
    void Update(const uint8_t* command);  // vf10 0x6865a0: chain 0's room effects into EAX, the 3D listener
};
static_assert(sizeof(ZSoundListenerDS) == 0x54, "ZSoundListenerDS layout");

// The DirectSound synth (ZSynthDS, vtable 0x73ad18, 0xb703 bytes).
struct ZSynthDS : ZSynth {
    IDirectSound8* m_ds;              // 0xb699
    IDirectSoundBuffer* m_primary;    // 0xb69d
    uint8_t m_probing;                // 0xb6a1
    uint8_t m_hardware;               // 0xb6a2: buffers in hardware
    uint8_t m_b6a3[0x60];

    ZSynthDS* Construct();               // 0x6858c0
    void Destruct();                     // 0x685910
    bool InitDevice();                   // vf3 0x6860b0: EAX's DirectSound 8, priority level
    ZSoundBufferDS* CreateBuffer();      // vf16 0x685930
    void CloseDS();                      // vf22 0x6868c0: the synth's close, then vf47
    ZSoundBufferDS* DuplicateBuffer(ZSoundBufferDS* voice);  // vf30 0x686190
    void DumpChains();                   // vf31 0x685990 (the lines are made, not shown)
    bool CreateListener();               // vf38 0x686ae0
    // vf45 0x685e30: the driver info (0x7c7628): hardware voices (up to 128) or else software ones (up to 64,
    // " (SW)"), EAX if a voice takes it; then the device released.
    bool Probe();
    bool CreatePrimary();                // vf46 0x6869a0: 44.1 kHz 16-bit stereo, looping
    void ReleaseDS();                    // vf47 0x686870
    void Caps();                         // vf51 0x6868e0 (asked, not kept)
    ZSoundBufferDS* ProbeVoice();        // 0x686020: a 22 kHz voice, or null
};
static_assert(sizeof(ZSynthDS) == 0xb703, "ZSynthDS layout");
#pragma pack(pop)

// 0x68ed00: "where: <the DirectSound/DirectMusic error's text>" made in a local buffer (the output is stripped).
void __fastcall DSError(int32_t hr, const char* where);
