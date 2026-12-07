// The frame (#42 of docs/HOOK_INVENTORY.md): FpsLimit on the original D3D8 path and the test build's per-frame call.
#include "log.h"
#include "mod/hooks.h"
#include "modern/modern.h"
#include <SDL3/SDL.h>

namespace {
void (*g_beforeFrame)();

// #42 ZRenderD3D::Present 0x5e6da0 (once a frame): a frame the Vulkan renderer did not pace (the original D3D8 path,
// or Renderer=Auto fallen back to it) paced here; its rate logged every 600 frames.
void(__thiscall* g_present)(void*);
void __fastcall Present(void* renderer, void*) {
    if (g_beforeFrame) g_beforeFrame();
    uint64_t paced = ModernFramesPaced();
    g_present(renderer);
    if (ModernFramesPaced() != paced) return;
    ModernPaceFrame();
    static Uint64 since = SDL_GetTicks();
    static uint32_t frames = 0;
    if (++frames % 600 == 0) {
        Uint64 now = SDL_GetTicks();
        Log("frame pacing (D3D8): frame %u, %.1f fps", frames, 600000.0 / static_cast<double>(now - since + 1));
        since = now;
    }
}
}  // namespace

void AddFrameHooks(void (*beforeFrame)()) {
    g_beforeFrame = beforeFrame;
    if (beforeFrame || ModernSetting("FpsLimit", 0) > 0) AddHook(0x5e6da0, &Present, &g_present, "ZRenderD3D::Present");
}
