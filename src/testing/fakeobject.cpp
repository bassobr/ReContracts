#include "testing/fakeobject.h"
#include <windows.h>
#include <cstring>

FakeObject::FakeObject(std::initializer_list<std::pair<int, int>> argumentCounts, uint32_t size) : m_size(size) {
    for (const auto& slot : argumentCounts) m_argumentCounts[slot.first] = slot.second;
    Build();
}

void FakeObject::SetArguments(int slot, int count) {
    m_argumentCounts[slot] = count;
    uint8_t* immediate = m_code + slot * kStub + 4 + 33 + 21 + 6;  // (the stub's add esp, 4*arguments)
    DWORD old;
    VirtualProtect(m_code, kSlots * kStub, PAGE_EXECUTE_READWRITE, &old);
    uint32_t pop = 4u * static_cast<uint32_t>(count);
    memcpy(immediate, &pop, 4);
    VirtualProtect(m_code, kSlots * kStub, old, &old);
    FlushInstructionCache(GetCurrentProcess(), m_code, kSlots * kStub);
}

void FakeObject::Build() {
    uint32_t size = m_size;
    // Between inaccessible pages, its end against the next one: a loop running off the object faults at once.
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    // Where it fits, in the upper half of its 64 KB allocation granule: the pointer's low half has bit 15 set, so an
    // unaligned dword made of its halves (fields of a stand-in shared by several methods, overlapping) is a kernel
    // address - faulting in both runs instead of reading whatever the heap holds there.
    uint32_t page = info.dwPageSize, body = (8 + size + page - 1) / page * page;
    uint32_t total = body + page <= 0x8000 ? 0x10000 : body + 2 * page;
    // (Top down: an index read far off it - a pattern times 4, wrapped - lands in system DLLs or nothing, not in the heap
    // or the test's own buffers. Not always the same in both runs: on the desktop PC it hit opengl32's data - methodgen
    // keeps such indices small, see index_fields.)
    m_pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, total, MEM_RESERVE | MEM_TOP_DOWN, PAGE_NOACCESS));
    uint8_t* guard = m_pages + total - page;
    VirtualAlloc(guard - body, body, MEM_COMMIT, PAGE_READWRITE);
    m_memory = guard - body + ((body - (8 + size)) & ~15u);
    *reinterpret_cast<uint32_t*>(m_memory) = Owner(this);  // (not read: the stubs carry their FakeObject)
    m_object = m_memory + 4;
    m_code = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSlots * kStub, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    // (Apart, not executable: code calling through an object pointer as if it were a vtable runs into the vtable's
    // entries - with them executable, garbage ran on, differently in the two runs, 0x547ef0; now a fault in both. From
    // a pool: an allocation each would reserve 64 KB of the address space, for some 10,000 stand-ins.)
    static uint8_t* pool;
    static uint32_t left;
    if (!s_freeVtables.empty()) {  // (a destroyed stand-in's)
        m_vtable = s_freeVtables.back();
        s_freeVtables.pop_back();
    } else {
        if (left < kSlots * 4) {
            pool = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x100000, MEM_COMMIT | MEM_RESERVE, PAGE_READONLY));
            left = 0x100000;
        }
        m_vtable = reinterpret_cast<void**>(pool);
        pool += kSlots * 4;
        left -= kSlots * 4;
    }
    DWORD old;
    VirtualProtect(m_vtable, kSlots * 4, PAGE_READWRITE, &old);
    // Per slot: lea eax, [esp+4]; push eax; push 0 (return address placeholder); push ecx; push slot; call Record;
    // add esp, 16; pop edx (the return address); add esp, 4*arguments; then the stack below filled with 0x9c (as the
    // methodgen tests' stub wrappers: a later callee's unset locals read alike under the original and the replacement,
    // the return address not left there either); jmp edx.
    uint32_t scratch = reinterpret_cast<uint32_t>(s_scratch);
    for (int slot = 0; slot < kSlots; ++slot) {
        uint8_t* stub = m_code + slot * kStub;
        // jmp $+4 over two bytes: the stub's first dword read as a pointer (a vtable entry taken for an object) is
        // 0xc3c302eb, the kernel's - a fault in both runs, not the low address the bytes after made (0x42f680)
        const uint8_t skip[] = {0xeb, 0x02, 0xc3, 0xc3};
        memcpy(stub, skip, sizeof(skip));
        stub += sizeof(skip);
        // Another thread than the test's, while this stands in for an engine global: on to the real object's slot -
        // mov eax, fs:[0x24]; cmp eax, [s_thread]; je own; mov eax, [m_forward]; test eax, eax; je own; mov ecx, eax;
        // mov eax, [eax]; jmp [eax + 4*slot]; own: (the stub below)
        uint8_t prefix[] = {0x64, 0xa1, 0x24, 0x00, 0x00, 0x00, 0x3b, 0x05, 0, 0, 0, 0, 0x74, 19, 0xa1, 0, 0, 0, 0,
                            0x85, 0xc0, 0x74, 10, 0x8b, 0xc8, 0x8b, 0x00, 0xff, 0xa0, 0, 0, 0, 0};
        uint32_t thread = reinterpret_cast<uint32_t>(&s_thread), forward = reinterpret_cast<uint32_t>(&m_forward),
                 offset = 4u * static_cast<uint32_t>(slot);
        memcpy(prefix + 8, &thread, 4);
        memcpy(prefix + 15, &forward, 4);
        memcpy(prefix + 29, &offset, 4);
        static_assert(sizeof(prefix) == 33, "the jumps above skip to its end");
        memcpy(stub, prefix, sizeof(prefix));
        stub += sizeof(prefix);
        const uint8_t head[] = {0x8d, 0x44, 0x24, 0x04, 0x50, 0x68, 0, 0, 0, 0, 0x51, 0x68};
        memcpy(stub, head, sizeof(head));
        FakeObject* owner = this;
        memcpy(stub + 6, &owner, 4);
        uint32_t index = static_cast<uint32_t>(slot);
        memcpy(stub + 12, &index, 4);
        stub[16] = 0xe8;
        int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&Record) - reinterpret_cast<uintptr_t>(stub + 21));
        memcpy(stub + 17, &rel, 4);
        uint32_t pop = 4u * static_cast<uint32_t>(m_argumentCounts[slot]), edi = scratch + 4;
        uint8_t tail[] = {0x83, 0xc4, 0x10,  // add esp, 16
                          0x5a,  // pop edx
                          0x81, 0xc4, 0, 0, 0, 0,  // add esp, pop
                          0xa3, 0, 0, 0, 0,  // mov [scratch], eax
                          0x89, 0x3d, 0, 0, 0, 0,  // mov [scratch + 4], edi
                          0x8d, 0xbc, 0x24, 0x00, 0xfc, 0xff, 0xff,  // lea edi, [esp - 0x400]
                          0xb9, 0x00, 0x01, 0x00, 0x00,  // mov ecx, 0x100
                          0xb8, 0x9c, 0x9c, 0x9c, 0x9c,  // mov eax, 0x9c9c9c9c
                          0xf3, 0xab,  // rep stosd
                          0xa1, 0, 0, 0, 0,  // mov eax, [scratch]
                          0x8b, 0x3d, 0, 0, 0, 0,  // mov edi, [scratch + 4]
                          0xff, 0xe2};  // jmp edx
        memcpy(tail + 6, &pop, 4);
        memcpy(tail + 11, &scratch, 4);
        memcpy(tail + 17, &edi, 4);
        memcpy(tail + 41, &scratch, 4);
        memcpy(tail + 47, &edi, 4);
        static_assert(4 + 33 + 21 + sizeof(tail) <= kStub, "slot stub too long");
        memcpy(stub + 21, tail, sizeof(tail));
        m_vtable[slot] = m_code + slot * kStub;
    }
    VirtualProtect(m_code, kSlots * kStub, PAGE_EXECUTE_READ, &old);
    VirtualProtect(m_vtable, kSlots * 4, PAGE_READONLY, &old);
    FlushInstructionCache(GetCurrentProcess(), m_code, kSlots * kStub);
    *static_cast<void***>(m_object) = m_vtable;
    memset(m_memory + 8, 0, size);
}

void FakeObject::Override(int slot, const void* fn) {
    DWORD old;
    VirtualProtect(&m_vtable[slot], 4, PAGE_READWRITE, &old);
    m_vtable[slot] = const_cast<void*>(fn);
    VirtualProtect(&m_vtable[slot], 4, old, &old);
}

void FakeObject::Reset() {
    calls.clear();
    memset(returns, 0, sizeof(returns));
    memset(m_memory + 8, 0, m_size);
}

FakeObject::~FakeObject() {
    VirtualFree(m_code, 0, MEM_RELEASE);
    s_freeVtables.push_back(m_vtable);  // (the pool's: for the next stand-in)
    VirtualFree(m_pages, 0, MEM_RELEASE);
}

uint32_t FakeObject::s_scratch[2];
std::vector<void**> FakeObject::s_freeVtables;
bool FakeObject::s_maskStack = false;
int FakeObject::s_budget = -1;
uint32_t FakeObject::s_thread = 0;

uint32_t __cdecl FakeObject::Record(uint32_t slot, void*, FakeObject* owner, const uint32_t* arguments) {
    if (s_budget > 0 && --s_budget == 0) RaiseException(0xe0000b0du, 0, 0, nullptr);
    owner->calls.push_back(0xca11 + slot);
    NT_TIB* tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());
    for (int i = 0; i < owner->m_argumentCounts[slot]; ++i) {
        uint32_t a = arguments[i];
        bool stack = a >= reinterpret_cast<uint32_t>(tib->StackLimit) && a < reinterpret_cast<uint32_t>(tib->StackBase);
        owner->calls.push_back(s_maskStack && stack ? 0x5ac0c000u : a);
    }
    return owner->returns[slot];
}
