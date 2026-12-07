// Audio=OpenAL: the EAX 3.0 the game sets, rendered by OpenAL Soft (dsoal-aldrv.dll beside the game) on a loopback
// device - deterministic: an impulse through the EAX listener properties gives a reverb tail of the EAX decay time,
// none with the room muted, and EAX occlusion lowers the direct sound.
#include "engine/sound/zsoundds.h"
#include "selftest.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace audiotest {
// The OpenAL entry points used (cdecl), and ALC_SOFT_loopback's.
using GetProc = void*(__cdecl*)(void*, const char*);
using Generate = void(__cdecl*)(int, unsigned*);
using SourceInt = void(__cdecl*)(unsigned, int, int);
using Source3f = void(__cdecl*)(unsigned, int, float, float, float);
using Eax = int(__cdecl*)(const GUID*, unsigned, unsigned, void*, unsigned);
constexpr int kStereo = 0x1501, kFloat = 0x1406, kChannels = 0x1990, kType = 0x1991, kFrequency = 0x1007;
constexpr int kRate = 44100;

struct OpenAL {
    HMODULE dll = nullptr;
    void* device = nullptr;
    void* context = nullptr;
    template <typename F> F At(const char* name) { return reinterpret_cast<F>(GetProcAddress(dll, name)); }
    template <typename F> F Alc(const char* name) { return reinterpret_cast<F>(At<GetProc>("alcGetProcAddress")(device, name)); }
    ~OpenAL() {
        if (context) At<int(__cdecl*)(void*)>("alcMakeContextCurrent")(nullptr), At<void(__cdecl*)(void*)>("alcDestroyContext")(context);
        if (device) At<int(__cdecl*)(void*)>("alcCloseDevice")(device);
        if (dll) FreeLibrary(dll);
    }
};

// One impulse (a 16-bit mono sample of full scale) from 1 m ahead, through the listener's EAX `listener` and the
// voice's EAX occlusion `occlusion` (mB): `seconds` of stereo float output.
bool Render(OpenAL& al, const EaxListenerProperties& listener, int occlusion, double seconds, std::vector<float>& out,
            char* failure, size_t failureSize) {
    static const GUID& kListener = *reinterpret_cast<const GUID*>(0x73ab60);  // the game's DSPROPSETID_EAX30_*
    static const GUID& kBuffer = *reinterpret_cast<const GUID*>(0x73ab70);
    auto eax = reinterpret_cast<Eax>(al.At<void*(__cdecl*)(const char*)>("alGetProcAddress")("EAXSet"));
    if (!eax) return snprintf(failure, failureSize, "no EAXSet"), false;
    unsigned buffer = 0, source = 0;
    al.At<Generate>("alGenBuffers")(1, &buffer);
    al.At<Generate>("alGenSources")(1, &source);
    short impulse[64] = {32767};
    al.At<void(__cdecl*)(unsigned, int, const void*, int, int)>("alBufferData")(buffer, 0x1101, impulse, sizeof(impulse), kRate);
    al.At<SourceInt>("alSourcei")(source, 0x1009, static_cast<int>(buffer));  // AL_BUFFER
    al.At<SourceInt>("alSourcei")(source, 0x202, 1);                          // AL_SOURCE_RELATIVE
    al.At<Source3f>("alSource3f")(source, 0x1004, 0.0f, 0.0f, -1.0f);         // AL_POSITION
    EaxListenerProperties props = listener;
    // EAX 3.0 buffer properties: all defaults (no obstruction, exclusion), occlusion as given (the game's ratios).
    struct { int direct, directHF, room, roomHF, obstruction; float obstructionLF; int occlusion; float occlusionLF,
             occlusionRoom, occlusionDirect; int exclusion; float exclusionLF; int outsideHF; float doppler, rolloff,
             roomRolloff, air; unsigned flags; } voice = {0, 0, 0, 0, 0, 0.0f, occlusion, 0.25f, 2.0f, 1.0f, 0, 1.0f,
             0, 0.0f, 0.0f, 0.0f, 1.0f, 7};
    static_assert(sizeof(voice) == 0x48, "EAX 3.0 buffer properties");
    int listenerError = eax(&kListener, 1, 0, &props, sizeof(props));  // ALLPARAMETERS, immediate
    int voiceError = eax(&kBuffer, 1, source, &voice, sizeof(voice));
    if (listenerError || voiceError) {
        snprintf(failure, failureSize, "EAXSet: listener error 0x%x, buffer error 0x%x", listenerError, voiceError);
        return false;
    }
    al.At<void(__cdecl*)(unsigned)>("alSourcePlay")(source);
    auto render = al.Alc<void(__cdecl*)(void*, void*, int)>("alcRenderSamplesSOFT");
    out.assign(static_cast<size_t>(seconds * kRate) * 2, 0.0f);
    for (size_t at = 0; at < out.size(); at += 8192) render(al.device, &out[at], static_cast<int>((out.size() - at < 8192 ? out.size() - at : 8192) / 2));
    al.At<Generate>("alDeleteSources")(1, &source);
    al.At<Generate>("alDeleteBuffers")(1, &buffer);
    return true;
}

// Energy per frame (both channels).
std::vector<double> Energy(const std::vector<float>& out) {
    std::vector<double> e(out.size() / 2);
    for (size_t i = 0; i < e.size(); ++i) e[i] = double(out[2 * i]) * out[2 * i] + double(out[2 * i + 1]) * out[2 * i + 1];
    return e;
}

// Energy per frame below ~1 kHz (two one-pole low-passes per channel): EAX's decay time is the mid and low frequencies'
// one, the highs decay faster (DecayHFRatio) and would shorten a broadband measurement.
std::vector<double> LowEnergy(const std::vector<float>& out) {
    const double a = 1.0 - exp(-2.0 * 3.14159265358979 * 1000.0 / kRate);
    double y[2][2] = {};
    std::vector<double> e(out.size() / 2);
    for (size_t i = 0; i < e.size(); ++i)
        for (int c = 0; c < 2; ++c) {
            y[c][0] += a * (out[2 * i + c] - y[c][0]);
            y[c][1] += a * (y[c][0] - y[c][1]);
            e[i] += y[c][1] * y[c][1];
        }
    return e;
}

// RT60 of the tail after `from` seconds: Schroeder's backward integral, its -5..-25 dB slope extrapolated to 60 dB.
double DecayTime(const std::vector<double>& e, double from) {
    size_t start = static_cast<size_t>(from * kRate);
    std::vector<double> edc(e.size() + 1, 0.0);
    for (size_t i = e.size(); i-- > start;) edc[i] = edc[i + 1] + e[i];
    if (edc[start] <= 0.0) return 0.0;
    double t5 = -1.0, t25 = -1.0;
    for (size_t i = start; i < e.size(); ++i) {
        double db = 10.0 * log10(edc[i] / edc[start] + 1e-30);
        if (t5 < 0.0 && db <= -5.0) t5 = double(i) / kRate;
        if (db <= -25.0) { t25 = double(i) / kRate; break; }
    }
    return t5 < 0.0 || t25 < 0.0 ? 0.0 : 3.0 * (t25 - t5);
}

// Sum of the energy in [from, to) seconds.
double Sum(const std::vector<double>& e, double from, double to) {
    double sum = 0.0;
    for (size_t i = static_cast<size_t>(from * kRate); i < e.size() && i < static_cast<size_t>(to * kRate); ++i) sum += e[i];
    return sum;
}

// EAX's generic environment (the game's EaxListener::Reset 0x68e860) with the given decay time and room.
EaxListenerProperties Generic(float decay, int room) {
    EaxListenerProperties p = {};
    p.environment = 0, p.environmentSize = 7.5f, p.environmentDiffusion = 1.0f;
    p.room = room, p.roomHF = -100, p.roomLF = 0;
    p.decayTime = decay, p.decayHFRatio = 0.83f, p.decayLFRatio = 1.0f;
    p.reflections = -2602, p.reflectionsDelay = 0.007f, p.reverb = 200, p.reverbDelay = 0.011f;
    p.echoTime = 0.25f, p.echoDepth = 0.0f, p.modulationTime = 0.25f, p.modulationDepth = 0.0f;
    p.airAbsorptionHF = -5.0f, p.hfReference = 5000.0f, p.lfReference = 250.0f, p.roomRolloff = 0.0f;
    p.flags = 0x3f;
    return p;
}
}  // namespace audiotest

SELFTEST(Audio_eax_reverb_on_openal_soft) {
    using namespace audiotest;
    OpenAL al;
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, "dsoal-aldrv.dll");
    if (!(al.dll = LoadLibraryA(path))) return snprintf(failure, failureSize, "%s not loaded (%lu)", path, GetLastError()), false;
    auto loopback = al.Alc<void*(__cdecl*)(const char*)>("alcLoopbackOpenDeviceSOFT");
    if (!loopback || !(al.device = loopback(nullptr))) return snprintf(failure, failureSize, "no ALC_SOFT_loopback device"), false;
    int attributes[] = {kChannels, kStereo, kType, kFloat, kFrequency, kRate, 0};
    al.context = al.At<void*(__cdecl*)(void*, const int*)>("alcCreateContext")(al.device, attributes);
    if (!al.context || !al.At<int(__cdecl*)(void*)>("alcMakeContextCurrent")(al.context))
        return snprintf(failure, failureSize, "no context"), false;
    if (!al.At<char(__cdecl*)(const char*)>("alIsExtensionPresent")("EAX3.0"))
        return snprintf(failure, failureSize, "OpenAL Soft offers no EAX3.0"), false;

    // The game's default reverb (ZSoundListenerDS::Update, chain kind 3) besides EAX's generic room at three decays.
    EaxListenerProperties game = Generic(0.85f, -1000);
    game.environment = 0x11, game.environmentSize = 100.0f, game.environmentDiffusion = 0.27f;
    game.roomHF = -2500, game.decayHFRatio = 0.21f, game.reflections = -2780, game.reflectionsDelay = 0.3f;
    game.reverb = -1434, game.reverbDelay = 0.1f, game.echoDepth = 1.0f, game.roomRolloff = 1.0f;
    // (EAX's decay time is RT60 of the mids; the game's diffusion 0.27 and HF ratio 0.21 measure shorter below 1 kHz:
    // 0.63 s on OpenAL Soft 1.25.2 - 0.78 s with diffusion 1, 0.82 s with HF ratio 1 - hence its wider bounds.)
    struct { const char* name; EaxListenerProperties props; double low, high; } cases[] = {
        {"generic 1.49 s", Generic(1.49f, -1000), 0.9, 1.1}, {"generic 4 s", Generic(4.0f, -1000), 0.9, 1.1},
        {"game default 0.85 s", game, 0.6, 1.1}};
    char measured[256] = "";
    std::vector<float> out;
    for (auto& c : cases) {
        double seconds = 2.5 * c.props.decayTime + 1.0;
        if (!Render(al, c.props, 0, seconds, out, failure, failureSize)) return false;
        auto e = LowEnergy(out);
        double from = c.props.reflectionsDelay + c.props.reverbDelay + 0.05;  // (past the direct sound and reflections)
        double rt = DecayTime(e, from);
        snprintf(measured + strlen(measured), sizeof(measured) - strlen(measured), "%s%s: RT60 %.2f s", *measured ? ", " : "", c.name, rt);
        if (rt < c.low * c.props.decayTime || rt > c.high * c.props.decayTime)
            return snprintf(failure, failureSize, "%s: reverb tail RT60 %.2f s, EAX decay %.2f s (%s)", c.name, rt, c.props.decayTime, measured), false;
    }
    // The room muted (EAX room -10000, as the game's MuteRoom 0x68e630 and 2D voices): no tail past 50 ms.
    if (!Render(al, Generic(1.49f, -10000), 0, 1.0, out, failure, failureSize)) return false;
    auto dry = Energy(out);
    double tail = 10.0 * log10(Sum(dry, 0.05, 1.0) / Sum(dry, 0.0, 1.0) + 1e-30);
    if (tail > -60.0) return snprintf(failure, failureSize, "room muted: tail %.1f dB of the whole (%s)", tail, measured), false;
    // EAX occlusion -4500 mB (the game's for a closed low-pass, LF ratio 0.25): the direct sound (first 2 ms) lower.
    if (!Render(al, Generic(1.49f, -10000), -4500, 1.0, out, failure, failureSize)) return false;
    auto occluded = Energy(out);
    double drop = 10.0 * log10(Sum(occluded, 0.0, 0.002) / Sum(dry, 0.0, 0.002) + 1e-30);
    if (drop > -10.0 || drop < -50.0) return snprintf(failure, failureSize, "occlusion -4500 mB: direct sound %.1f dB (%s)", drop, measured), false;
    snprintf(failure, failureSize, "%s; room muted: tail %.0f dB; occlusion -4500 mB: direct %.1f dB", measured, tail, drop);
    return true;
}
