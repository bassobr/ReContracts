#pragma once
#include <cstdint>

#pragma pack(push, 1)
// The scene (sys+0xa5; enginedatabase.cpp): a few of its own slots. +0x44 32 owned objects, +0xc4 a KeyList, +0xc8 a
// pair of counters (+0xa04 / +0xa0c of it), +0xbb0 / +0xbb1 two pause reasons, +0xbb3 the time they began.
struct ZEngineDataBase {
    // 0x427460: three updates (0x426f00, 0x4258b0, 0x4282d0), then the sound engine's, 0x793df4's and the renderer's
    // vf6 (each when there); eax the last one's.
    uint32_t Update();
    // 0x428270: the 32 objects deleted (vf0(1)), the KeyList destroyed and freed (0x42c270, 0x423490); then the
    // counters cleared (0x4212e0), eax its.
    uint32_t Clear();
    // 0x4282d0 (the third step of 0x427460): the system's vf4, Clear, the graphics' (sys +0x18ae, +0x1c) vf4; the
    // blocks +0xbb7 / +0xbbb, +0x2c55 and +0x40 freed (0x423490) and cleared; 0x4258b0, 0x4255f0, the scene's +0x6d29
    // 0x429a50, 0x425640, the member +0x2c59's vf3; each manager in the chain from sys +0x1719 (+8 the next) vf37 and
    // vf15; the system's vf48, 0x426340, Release; +8 deleted (vf0(1)) and cleared; 0x424a50, 0x425590; then the
    // system's vf3 (a tail call), its eax.
    uint32_t Unload();
    // 0x428410: back to a kept state `saved` - one hold (+0x6d1d) fewer, the system's vf4, 0x4258b0, Unload, the sound
    // engine's / 0x793df4's / the renderer's vf6 (each when there), the system's vf3, the clock's vf40; the blocks and
    // counters taken back (+0x40, +0x2c55, +0xad8, +0xbc9, +0xafc, +4, the 32 objects +0x44, 0x2000 bytes +0xc4d,
    // +0x2c4d, +0xc4), the clock's +4 (when set), the system's +0x38 / +0x3c (then its vf81), +0x28 and +0x1711; the
    // managers (sys +0x1719) given its list +0x110 (vf39; a LINKSORTREFTAB(8, 0) made when none) or, without them, the
    // list deleted. eax its +0x2130.
    uint32_t Restore(uint8_t* saved);
    // 0x425950: the level's start with a progress fade (0x428160 level 12, steps of the count over twice the handles
    // plus the events +0x6d25): the database's +0xad8 vf44, each handle's geom (0x429990) +0x54 vf44; each event
    // (+0x6d21 along +0x1c) flagged 1 (+0x32) given vf16(1, 0, 0) unless its node (+4, its +8) is hidden (+0x3c 0x400,
    // +0x33 bit 2 overrides) and its node's vf72; 0x4408a0; the events flagged 2 the same with vf16(2, 0, 0) (no vf72);
    // the database's vf45; each handle's geom flagged 0x800000 (0x617be0) and its +0x54 vf45. eax 0.
    uint32_t Activate(void* handles);
    // 0x425740 (loading, after 0x4256a0): the geoms' kept states back from the block +0xafc (its first dword set: the
    // root's vf133(1)): from +0x10 each node of the root's walk (+0xad8: +8, vf10) of a 0x100000 class that is a
    // 0x100020 (0x618aa0) and whose geom says so (vf135) reads its part (vf144(cursor) -> the next); the records
    // after skipped to -1 by the scene index (sys +0x18ae +0x1c: vf21), which gets the rest (vf18(after -1, up to
    // +0xafc + +0xaf8)). eax vf18's.
    uint32_t RestoreGeomStates();
    // 0x429370 (each frame): the timed events due - while the priority list +0xc8 (vf2) has entries, from its first
    // (+0xacc): entries whose event (0x40d530 of the value) is gone or whose geom (+4) is not active (its node's
    // 0x800000) taken out (0x421220, the next); the first event not yet due (the clock sys +0x38 not past its +0x10)
    // ends it all. A due one: the assertion without its geom's +0x10 (or that one's +0x10); sys +0x30 its time; the
    // time moved on by its period (+0xc x 1024, cut) and the entry put back (vf0); unless paused (+0xbb0) without its
    // +0x33 bit 0: fired - when no single event is chosen (+0x6d39) or it is that one - by 0x42b6a0(event) on the
    // global 0x7935a4, or, profiled (+0x14), by 0x42b710(geom) between two ticks (vf97, lines 4570 / 4580) added to its
    // profile entry (+0x24; made as GeomTimedUpdate's, +4 0x8000008, +0xc the event's handle).
    void RunTimedEvents();
    // 0x421eb0 (loading, with a kept level state at sys +0x18b6): a stream (0x434390) over 0xc800 bytes on the stack
    // filled from it (0x434420(state, 2)), its reading set up (0x4345d0(1, 4)) and chunk 1 entered (0x4345f0); +0xbc0
    // 1; then from it the pause flag +0xbb0 (a byte), the time +0xbb3, +0x6d35 (dwords), +0xbac (a byte), the system's
    // vf1, 0x422270 and the names (0x4263e0); the system's vf45's vf25; the stream destroyed (0x4343f0).
    void LoadKeptState();
    // 0x421ff0 (loading a saved game kept at sys +0x18b6): a stream (0x434390) over 10,000,000 bytes of the module's
    // new (0x423570; the system's vf4 after it), set up (0x4345d0(5, 0x14)) and filled (0x434420(state, 3)); the fade
    // at level 12 (0x428160(12, 0, 0)); from it the renderer (sys +0x18ae vf19), the sound engine (+0x18aa vf36),
    // the geom manager (+4: 0x42dd40), the renderer (vf20), 0x793df4 (vf58), chunk 10 (0x4345f0), the managers
    // (sys +0x1711 vf35) and 0x421840 - each given the stream, the optional ones when there; the state dropped (sys
    // +0x18b6 0), the system's vf3, +0xbc0 0, the memory freed (0x423490), the KeyList +0xc4 merged (0x42c610); each
    // node of the root's walk its geom's vf6 and, flagged 0x10000 and 0x40000 but not 0x2c00, handed to the scene's
    // +0x6d29 (0x429a60); the fade at 12 with 1; the stream destroyed (0x4343f0).
    void LoadSavedGame();
    // 0x421d50 (ret 4; a saved game to load through the load screen): a stream (0x434390) over 0xc800 bytes on the stack
    // filled from `state` (0x434420(state, 1); 0x4345d0(0, 0); chunk 0); its version (0x434a90) 0x40 and a level name
    // (0x434d10) or al 0. Then 0x4223d0; a name with "_main" (FindI) gets "_LOAD" over it, the globals' (0x427960) vf24
    // "LoadGameOnLoadScreen" (state, 2) and no state kept; the level loaded (0x4222c0), sys +0x18b6 the state (or 0),
    // the name freed (0x423490). al 1.
    uint8_t LoadGame(void* state);
    // 0x4218b0 (ret 4): the game saved into `target` (0x433eb0's parts 1, 3, 2; al whether any said so) through a stream
    // (0x4337a0) over 10,000,000 bytes of the module's new, the root's nodes flagged by 0x619700(1) around it (0 after):
    // part 1 chunk 0 - 0x40 and the level's name (+0x18's first, +6) past the game's directory (sys vf65; compared
    // without case, a separator after it skipped); part 3 (5, 0x14) - the sound engine (vf37), the geom manager (+4,
    // its Save), the renderer (vf18), 0x793df4 (vf59), chunk 10, the managers (sys +0x1711 vf34), 0x421870; part 2
    // chunk 1 - the pause flag +0xbb0, its time +0xbb3, +0x6d35, +0xbac, the system (vf0), 0x422220 and the names
    // (0x4263a0).
    uint8_t SaveGame(void* target);
    // 0x4212f0 (the constructor; ret 4, eax this): for `level` - +0x10 / +0x14 0; the tables +0x18 (0x60ddb0(8, 0x855)),
    // the priority list +0xc8, a REFTAB32 +0xb00, the level's name +0xbcd (a ZString, given `level`), the registry
    // +0x2c59 (0x6129c0); the system's vf93 of its ticks (vf97, line 300) with the same place; its fields cleared
    // (+0x6d29 the default 0x793098, +0x6d35 1; the 32 objects +0x44, the 0x800 names +0xc4d); +0xaf4 a 0x431c10 of
    // the module's new (8 bytes) or none; +0xbc1 1 for a level ending ".WLD" or ".WL2".
    ZEngineDataBase* Construct(const char* level);
    // 0x4274b0 (ret 0xc; the scene's console commands - `name` without case, `arg` its argument): Cams: each camera of
    // the managers' list (sys +0x1719 vf38; vf18 / vf24) asked (the list's vf38, a float dropped) and with a geom (its
    // key) measured (vf86; the rectangle then scaled to the screen and left unused), vf17 at (0, 0, 0) and vf89;
    // KillScript (10 characters) atoi of the argument, unused; ScriptStatus (10) 0x793df4's vf26, then its vf27(1) and
    // vf27(0) until 0; Globals 0x793dfc's vf4; ZDefines +0x2c59's vf4; Msg nothing; Dump (with an argument) the
    // managers' vf36(arg); Reload the level of the scene's name again (0x422350, 0x4222c0); InfAmmo +0xbac 1;
    // XpressQuit exit(0); disableCUI / enableCUI the registry's "CUI" (vf34) given to the root (+0xad8; 0x43fce0) under
    // the command's name index (0x425ee0); DumpTrees al 1; DumpGeomMem / DumpEventMem the scene's +4 0x4300c0 /
    // 0x4300d0; DumpUsedResources 0x42b1f0. al 0 but for DumpTrees.
    uint8_t Command(uint32_t kind, const char* name, const char* arg);
    // 0x429ce0 (loading, after RestoreGeomStates): the rooms' portals. The rooms (the root's nodes that are 0x100021,
    // 0x618aa0; their geoms, at most 256 - the assertion past) mark their gates (+0x9c, keys; vf18 / vf22) +0x24 1;
    // each gate without a partner (+0x1c) takes the one 0x43cda0 finds: both keys crossed (0x429980), both +0x20 the
    // next pair number (from 1; the assertion at 0x200) and +0x24 0. Per room its gates with partners and the
    // partners' rooms (0x6194f0 of the partner's node; the assertion when none or this one) - sorted (qsort with
    // 0x429cc0; at most 54, unchecked as in the game) - become portals of 0x38 bytes (+0x78, count +0x74; the
    // assertion at the 32nd target room): +0x34 1 unless the gate is 0x43d570, +0x30 the target, the gate's +0x18 the
    // portal; of a pair the second takes the gate's outline (0x43cbc0, each corner by its vf17) for itself and,
    // corners reversed, for the first. Per room its portals' corners by its vf19 and the target rooms once each (a
    // REFTAB32: +0x80 12-byte entries, count +0x84 - both kept without targets); per target the rooms seen through
    // (0x42a4e0 into a REFTAB32: the entry's count and, when any, a list of them - 0x429990 asked of each, unused).
    // Memory from the module's new (0x423570).
    void BuildPortals();
    // The scene's names (+0xc4d, 0x800 slots; +0x2c51 the count) and their hash set +0x2c4d (a ZHashBase for 0x800,
    // vtable 0x71213c: vf4 a name's two hashes, vf5 equal names; 8-byte entries {name, index} +0x18, a bit each +4,
    // +0x10 the count, +0x14 the longest probe, +0x1c the probes' running mean).
    // 0x425ee0: `name`'s index (lower-cased): the set's when there (probing by double hashing up to the longest probe),
    // else `index` (0: the next count) with a copy of the name (the system's small heap) entered. The set made first
    // when none, then CAM_ENTERCAMERA 0x7ff and CAM_LEAVECAMERA 0x7fe (twice) added. The index in ax.
    uint16_t AddName(const char* name, uint32_t index);
    // 0x4263e0: chunk 4 - the names cleared (0x426340), a new set, then 0x800 names read (0x434d10; each copied,
    // entered at its slot and freed). eax 0x800.
    uint32_t LoadNames(void* stream);
    // 0x4226f0 / 0x422680: pause reason A (+0xbb0) / B (+0xbb1) set or cleared; the first reason in remembers the time
    // (sys +0x28 into +0xbb3), the last one out moves the clock's offset (sys +0x44) on by the time paused.
    void PauseA(uint8_t on);
    void PauseB(uint8_t on);
    // 0x422400: one hold (+0xbc9) fewer.
    void Release();
    // 0x422410: whether anything holds it (+0xbc9 above 0): the count with its low byte made that.
    uint32_t Held();
    // 0x42a4e0 (ret 0xc; BuildPortals' view of `room` into `target`): per portal of `room` (+0x78, count +0x74; corners
    // by the room's vf16 rotation and position) a box - the frame of its normal (an assertion when the corners span
    // nothing), a side and their cross product; the corners' extents in it (half of them as the half sizes, 10 deep
    // along the normal; centred at the most - half) - tested (0x6220b0) against each geom of
    // `target`'s lists (vf165 then vf164: {first, last} ranges of 0x70-byte nodes; 0x6185e0 their frame, +0x30 the box
    // centre, +0x40 its half sizes). A hit whose resource (+0x68, sys +0x18ae ->+0x18 vf4) lacks flag 0x10000 goes
    // into `seen` (vf1, the key by 0x429970), and so do its linked geoms (+0x6c by the scene's +0x6d2d vf2) not yet
    // marked (+0x3c & 0x10040000): marked 0x10000000 meanwhile (0x617be0), cleared at the end. On the x87 as there.
    void PortalGeoms(void* seen, uint8_t* room, uint8_t* target);
};

// 0x425be0 (stdcall): the comma-separated `names` (cut in place) given the values of the DBLK `block` (after its 4-byte
// head) one each, by type, to the scene's value store (sys +0xa5, +0x2c59): 1 doubles (as floats on the stack) / 2
// floats vf12(.., 3), 3 ints vf13(.., 2), 4 / 5 a string vf16(.., 0xc / 0xe), 7 / 12 the element itself vf15(.., 0xf),
// 8 / 10 / 11 an int vf24(.., 0x10 / 0x12 / 0x13), 9 the references in a REFTAB(0x20, 0) vf17(.., 0xf); any other
// type (6, the end) stops.
void __stdcall SceneSetValues(char* names, uint8_t* block);

// A lap timer (enginedatabase.cpp): +0 the frame its laps count for, +4 the laps, +8 the 64-bit tick (the start,
// then the lap's length).
struct LapTimer {
    uint32_t m_frame;
    uint32_t m_laps;
    uint64_t m_ticks;

    // 0x42b350: in a new frame (sys +0x34) the laps restart; the tick read (the system's vf97, line 5457). eax its low half.
    uint32_t Start(uint32_t unused);
    // 0x42b3a0: the lap's length (vf97, line 5461, less the start) kept; one more lap. eax the laps.
    uint32_t Stop(uint32_t unused);
};
#pragma pack(pop)
static_assert(sizeof(LapTimer) == 0x10, "LapTimer layout");

// 0x42b440 (ret 8; on a LapTimer with a float +0x10): a geom's frame update (vf47) - timed by the lap timer under the
// name "<class>::<name>" when +0x10 is 1.0 (Start "ClassFrameUpdate", Stop) - and, with the host's profile table
// (0x793dd4 +0xc), its ticks (vf97, lines 5489 / 5506) added to `record`'s entry (+0x24; made first: the table's vf1,
// 24 bytes cleared, +4 0x8000010, +8 the geom's 0x429980, +0xc the record's handle, +0x10 the class name); without
// the table the entry is dropped.
void __fastcall GeomTimedUpdate(uint8_t* self, void*, uint8_t* geom, uint8_t* record);

// 0x429bc0 (thiscall; a batch of up to 50 nodes at +0, count +0xc8 - its keys turned to nodes by 0x429b00): the
// nodes to hand on (0x4299d0(this, nodes, count); its eax returned): each node not flagged 0xc00 (+0x3c) whose geom
// class has 0x800000 and with +0x6c; of a 0x100000 class (none without a geom: 0x200002) instead its parts (from the
// geom's +8 along its vf108) with +0x6c and not 0xc00 - each flagged 0x3000000 (0x617be0) unless both are set, taken
// when their own class has 0x800000. (At most 128, unchecked as in the game.)
uint32_t __fastcall BatchCollect(uint8_t* batch);
