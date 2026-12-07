#include "modern/modern.h"
#include "log.h"
#include <SDL3/SDL.h>
#include <windows.h>

bool ModernSdlInit(uint32_t subsystems) {
    static bool hinted = false;
    if (!hinted) {
        SDL_SetHint(SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP, "0");
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
        hinted = true;
    }
    if ((SDL_WasInit(subsystems) & subsystems) == subsystems) return true;
    if (SDL_InitSubSystem(subsystems)) return true;
    Log("SDL_InitSubSystem(0x%x) failed: %s", static_cast<unsigned>(subsystems), SDL_GetError());
    return false;
}

namespace {
uint64_t g_paced;
}

void ModernPaceFrame() {
    ++g_paced;
    static const int limit = ModernSetting("FpsLimit", 0);
    if (limit <= 0) return;
    static Uint64 next = 0;
    Uint64 now = SDL_GetTicksNS(), step = 1000000000ull / static_cast<Uint64>(limit);
    if (next > now) SDL_DelayPrecise(next - now);
    next = (next > now ? next : now) + step;
}

uint64_t ModernFramesPaced() { return g_paced; }
