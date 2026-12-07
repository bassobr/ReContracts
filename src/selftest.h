#pragma once
#include <cstddef>

// Differential self-tests: compare reimplementations with the original code inside the running game.
// They run once, on the game's first DirectInput8Create call (its CRT is initialised by then), and only when
// ReContracts.selftest exists next to HitmanContracts.exe. Results go to ReContracts.log.
// Phases: 0 those (SELFTEST), 1 late (SELFTEST_LATE).
using SelfTestFn = bool (*)(char* failure, size_t failureSize);

struct SelfTestRegistrar {
    SelfTestRegistrar(const char* name, SelfTestFn fn, int phase = 0);
};

#define SELFTEST(name)                                                    \
    static bool name(char* failure, size_t failureSize);                 \
    static SelfTestRegistrar s_selftest_##name(#name, name);             \
    static bool name(char* failure, size_t failureSize)

// Late tests need the running game (e.g. the D3D device): they run from the renderer's Present, after
// kLateSelfTestFrame frames.
#define SELFTEST_LATE(name)                                               \
    static bool name(char* failure, size_t failureSize);                 \
    static SelfTestRegistrar s_selftest_##name(#name, name, 1);          \
    static bool name(char* failure, size_t failureSize)

// Where a test is (two numbers, e.g. iteration and case), named in its crash report; reset before each test.
inline volatile unsigned g_selfTestStep[2];

bool SelfTestsRequested();
bool SelfTestRunning();  // (faults inside one are the test's own)
int SelfTestFrame();  // frames presented so far (counted while self-tests are requested)
void RunSelfTestsIfRequested();
void RunLateSelfTestsWhenDue();  // call once per frame
constexpr int kLateSelfTestFrame = 300;

// Deterministic generator so a failure can be reproduced from the logged seed.
struct TestRandom {
    unsigned state;
    unsigned Next() { state = state * 1103515245u + 12345u; return state >> 8; }
    unsigned Below(unsigned n) { return Next() % n; }
};
