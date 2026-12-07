#!/usr/bin/env python3
"""reverbmeter.py WAV...: level and a blind reverb estimate of game audio recordings (16-bit PCM WAV), to compare runs
with EAX on and off (Audio=OpenAL). Per file: RMS (dBFS), the count of free decays (stretches
of at least 150 ms where the 10 ms energy envelope falls steadily, starting 25 dB or more above the quietest 10 %) and
their median decay as RT60 (60 dB / slope). Reverb makes sounds die away slower: a longer median RT60."""
import array
import math
import sys
import wave


def envelope(path):
    with wave.open(path, "rb") as w:
        assert w.getsampwidth() == 2, f"{path}: 16-bit PCM only"
        channels, rate = w.getnchannels(), w.getframerate()
        samples = array.array("h", w.readframes(w.getnframes()))
    if sys.byteorder == "big":
        samples.byteswap()
    hop = rate // 100 * channels  # (10 ms)
    total = sum(s * s for s in samples)
    rms = 10 * math.log10(total / max(len(samples), 1) / 32768.0**2 + 1e-12)
    env = [10 * math.log10(sum(s * s for s in samples[i:i + hop]) / hop / 32768.0**2 + 1e-12)
           for i in range(0, len(samples) - hop + 1, hop)]
    return rms, env


def decays(env, minimum=15):
    floor = sorted(env)[len(env) // 10]
    found, i = [], 0
    while i < len(env) - minimum:
        j = i
        while j + 1 < len(env) and env[j + 1] < env[j] + 0.5 and env[j + 1] > floor + 3:
            j += 1
        if j - i + 1 >= minimum and env[i] - floor >= 25 and env[i] - env[j] >= 10:
            xs = range(j - i + 1)
            mx, my = (j - i) / 2, sum(env[i:j + 1]) / (j - i + 1)
            slope = sum((x - mx) * (env[i + x] - my) for x in xs) / sum((x - mx) ** 2 for x in xs) * 100  # dB/s
            if slope < 0:
                found.append(-60 / slope)
        i = j + 1
    return found


if __name__ == "__main__":
    for path in sys.argv[1:]:
        rms, env = envelope(path)
        rts = sorted(decays(env))
        median = rts[len(rts) // 2] if rts else float("nan")
        print(f"{path}: {len(env) / 100:.1f} s, RMS {rms:.1f} dBFS, {len(rts)} free decays, median RT60 {median:.2f} s")
