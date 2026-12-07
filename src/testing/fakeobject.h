#pragma once
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

// Self-test support: a stand-in for an engine object reached through its vtable (400 slots). Every virtual call is logged as
// {0xca11 + slot, argument...} into `calls` and returns `returns[slot]`; slots take the argument counts given
// (thiscall, callee pops), others none. Machine-code stubs in an executable page. Single-threaded use only.
// The object is a vtable pointer followed by `size` bytes of zeroed fields.
class FakeObject {
public:
    explicit FakeObject(std::initializer_list<std::pair<int, int>> argumentCounts = {}, uint32_t size = 0x1400);
    ~FakeObject();
    FakeObject(const FakeObject&) = delete;
    FakeObject& operator=(const FakeObject&) = delete;

    void* Object() { return m_object; }  // what the engine sees
    uint8_t* Fields() { return static_cast<uint8_t*>(m_object); }  // to preset fields (offset 4 and up)
    void Override(int slot, const void* fn);  // e.g. float or cdecl slots
    void SetArguments(int slot, int count);  // (a slot whose count the vtable could not tell)
    // While it stands in for an engine global (the methodgen tests' Swap): other threads' calls go to the real object.
    void SetForward(void* real) { m_forward = real; }
    void Reset();  // clears calls, returns and fields (not the vtable pointer: a constructor's real vtable stays)
    // What the tests keep in the dword before an object: its FakeObject as a kernel address (code reading it as an
    // owner object faults in both runs instead of writing into the FakeObject).
    static uint32_t Owner(FakeObject* f) { return reinterpret_cast<uint32_t>(f) ^ 0x80000000u; }

    static constexpr int kSlots = 400;
    static constexpr int kStub = 128;  // the machine code per slot
    static bool s_maskStack;  // (methodgen tests) arguments on this thread's stack noted as 0x5ac0c000 (layouts differ)
    static int s_budget;  // (methodgen tests) calls left before one raises 0xe0000b0d: a loop the stand-ins never end (< 0: unlimited)
    static uint32_t s_thread;  // (methodgen tests) the testing thread: others reach a forwarding stand-in's real object
    std::vector<uint32_t> calls;
    uint32_t returns[kSlots] = {};

private:
    // The stubs pass their FakeObject (not read from the object's memory: a method storing there - or the tests' wiring
    // of an object embedded at offset 4, over its owner's vtable - made calls run through the FakeObject's own members).
    void Build();
    static uint32_t __cdecl Record(uint32_t slot, void* self, FakeObject* owner, const uint32_t* arguments);
    static uint32_t s_scratch[2];  // eax and edi while a slot stub fills the stack (single-threaded)
    static std::vector<void**> s_freeVtables;  // destroyed stand-ins' vtables (from the constructor's pool)
    uint8_t* m_memory;  // {owner, vtable, fields}
    uint8_t* m_pages;  // the reservation around it (guard pages before and after)
    void* m_object;
    uint32_t m_size;
    uint8_t* m_code;  // the stubs; the vtable apart, read-only once built (code writing through what it takes for a
    void** m_vtable;  // data pointer at offset 0 faults there in both runs, instead of overwriting the test's state)
    int m_argumentCounts[kSlots] = {};
    void* m_forward = nullptr;
};
