#pragma once
#include <cstdint>

#pragma pack(push, 1)
// The synth (one per process, engine +0x4cba; SynthRoot vtable 0x73b068 -> ZSynth 0x73a4d0 -> DS 0x73ad18): runs on
// the synth worker thread 0x67bb40, works through the engine's command buffer (0x7b5410) and writes replies
// (0x7c5418). See re/sound-survey.md 1.4 and 2. Voices are ZSoundBuffers, reached through their vtables only.
struct ZSynth {
    struct Chain {  // 0x110 bytes: a voice's effect chain from commands 0x40-0x71
        uint32_t m_a, m_b;    // from command 0x41
        uint32_t m_count;     // 0x08
        uint32_t m_0c;
        struct {
            uint32_t* command;
            uint32_t kind;     // 1 low-pass, 2 reverb, 3 default reverb, 7
        } m_entries[0x20];    // 0x10
    };

    void* m_vtable;                 // 0x00
    uint8_t m_ready;                // 0x04: command 0x1110
    uint8_t m_05;
    uint8_t m_06, m_07;             // command 0x301 clears
    uint8_t m_08;                   // command 0x300 sets
    uint32_t m_09, m_0d, m_11, m_15;
    uint8_t* m_19;                  // command 0x301 clears m_1d bytes there
    uint32_t m_1d;
    uint32_t m_21;                  // 0xbb after command 0x200
    uint8_t m_25[0xc];
    uint32_t m_bufferIds[0x80][2];  // 0x31: {voice id, index} of voices a command touched
    int32_t m_bufferIdCount;        // 0x431
    uint32_t m_finished[0x1000];    // 0x435: voice ids for replies 0x1001
    uint32_t m_replies1002[0x1000]; // 0x4435
    uint32_t m_starved[0x400];      // 0x8435: replies 0x1003
    int32_t m_finishedCount;        // 0x9435
    int32_t m_replies1002Count;     // 0x9439
    int32_t m_starvedCount;         // 0x943d
    uint8_t m_running;              // 0x9441
    uint32_t* m_commandRead;        // 0x9442
    uint32_t* m_replyWrite;         // 0x9446
    int32_t m_playing;              // 0x944a
    int32_t m_944e;
    char* m_streamFile;             // 0x9452
    uint8_t* m_bank1;               // 0x9456
    uint32_t m_bank1Id;             // 0x945a
    uint32_t m_945e;
    uint8_t** m_voices;             // 0x9462
    uint8_t m_9466[8];
    void* m_listener;               // 0x946e
    uint32_t m_9472, m_9476, m_947a, m_947e;
    int32_t m_voiceCount;           // 0x9482
    void* m_streamer;               // 0x9486
    int32_t m_chainCount;           // 0x948a
    Chain m_chains[32];             // 0x948e
    uint8_t* m_bank2;               // 0xb68e
    uint8_t m_touchSamples;         // 0xb692: after each command batch (vf41)
    int32_t m_streamCount;          // 0xb693: NumberOfStreams
    uint8_t m_b697;
    uint8_t m_useEax;               // 0xb698

    ZSynth* ConstructRoot();                         // 0x688b40
    void CreateVoices();                             // vf0 0x688c10
    uint8_t* AllocVoice(uint32_t priority, uint8_t* sample, uint32_t);  // vf2 0x688f00
    void Reset();                                    // vf4 0x688db0 (command 0x80)
    void ResetReplyBuffer();                         // vf6 0x6896b0
    uint32_t PostReplies();                          // vf7 0x689a00
    void CollectVoiceEvents();                       // vf10 0x6896f0
    void WriteReplies();                             // vf11 0x689820
    uint32_t SampleFrames(const uint8_t* sample);    // vf17 0x688ed0: bytes / rate / channels
    uint8_t* Bank1Record(uint32_t offset);           // vf18 0x688eb0
    static uint32_t __stdcall Worker(ZSynth* synth); // 0x67bb40: the synth thread
    bool Open();                                     // vf20 0x688d30
    void UnloadBanks();                              // vf21 0x688de0
    void Close();                                    // vf22 0x688c70
    void SetStreamFile(uint32_t id, const char* name);  // vf26 0x688d60: the id unused
    void ProcessCommands();                          // vf27 0x689080
    void Update();                                   // vf28 0x6899b0
    void Command300();                               // vf36 0x689660
    void Command301();                               // vf37 0x689680
    uint8_t* FindVoice(int32_t index, uint32_t id);  // 0x689010: by index if it fits, else by id
    void AddBufferId(uint32_t id, uint32_t index);   // 0x6897c0
    uint8_t* SampleRecord(uint8_t* entry);           // 0x688ff0: bank 1 + entry+4

    // ZSynth (vtable 0x73a4d0) over the root:
    ZSynth* Construct();                             // 0x67d170
    bool TryLockReplies();                           // vf8 0x67d3c0: event 0x7c5410
    bool CommandsWaiting();                          // vf14 0x67c4e0: event 0x7b5408 not set
    uint32_t CommandsDone();                         // vf15 0x67c500: event 0x7b5408 set
    uint32_t SignalReplies();                        // vf9 0x67d3e0: event 0x7c7418
    bool OpenSynth();                                // vf20 0x67d6d0: the reply event, root Open, listener (vf38)
    void UnloadSynthBanks();                         // vf21 0x67d2e0
    void CloseSynth();                               // vf22 0x67d310
    bool CreateStreamer();                           // vf23 0x67d330
    int32_t LoadBank1(int32_t size, const char* name);  // vf24 0x67d260 (g_pSysFile vf23)
    int32_t LoadBank2(int32_t size, const char* name);  // vf25 0x67d2a0
    void ProcessSynthCommands();                     // vf27 0x67d6b0
    void UpdateSynth();                              // vf28 0x67d690: the streamer first
    void DumpChains();                               // vf31 0x67d470 (output stripped)
    void SetChains(uint32_t* const* chains, int32_t count);  // vf34 0x67d660: vf35 each
    uint32_t Window();                               // vf39 0x67d3f0: the renderer's (else the system's) HWND
    uint8_t* Bank2Record(uint32_t offset);           // vf40 0x67d710
    void TouchSamples();                             // vf41 0x67d410: (no effect)
    void SetVoiceCount(int32_t count);               // vf42 0x67d1d0: at most the driver's
    uint8_t SetUseEax(uint8_t on);                   // vf43 0x67d210: if the driver has EAX
};
#pragma pack(pop)
static_assert(sizeof(ZSynth) == 0xb699, "ZSynth layout");
