#pragma once
#include <cstdint>

// Calls into the unchanged game: its functions at their original addresses (a hooked one through its detour).

// OrigFn<void*(__cdecl*)(size_t)>(0x5e2b00)(n)
template <typename F> F OrigFn(uint32_t address) { return reinterpret_cast<F>(static_cast<uintptr_t>(address)); }

// The game tests `this` against null in places; a volatile copy keeps the compiler from assuming non-null.
template <typename T> bool IsNullThis(T* self) {
    T* volatile copy = self;
    return copy == nullptr;
}

// A virtual call by slot number, as the game makes it (thiscall).
template <typename R, typename... A> R CallVirtual(void* object, int slot, A... args) {
    using Fn = R(__thiscall*)(void*, A...);
    return (*reinterpret_cast<Fn**>(object))[slot](object, args...);
}
