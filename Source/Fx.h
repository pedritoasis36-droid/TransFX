// Motor de audio (C++ puro, sin JUCE): stutter, tape stop, filtro y eco.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct FxParams {
    bool tape = false, stutter = false;
    float tapeSeconds = 1.0f;
    double sliceBeats = 0.25;
    float filter = 0.0f;   // -1 = pasa bajos, 0 = apagado, +1 = pasa altos
    float echo = 0.0f;     // 0..1
    double bpm = 120.0;
};

class FxEngine {
public:
    void prepare(double sampleRate) {
        sr = sampleRate;
        size = (int)(sr * 8.0);
        for (int c = 0; c < 2; ++c) {
            stRing[c].assign(size, 0.f); loop[c].assign(size, 0.f);
            tpRing[c].assign(size, 0.f); delay[c].assign(size, 0.f);
            ic1[c] = ic2[c] = 0.f;
        }
        w = 0; stMix = 0.f; loopLen = 1; loopPos = 0; stWasOn = false;
        state = Live; rate = 1.0; readPos = 0.0; xfade = 0.f;
        filt = 0.f; send = 0.f;
    }

    // Procesa una muestra estereo en el sitio.
    void process(float& l, float& r, const FxParams& p) {
        float x[2] = { l, r };
        const double beat = sr * 60.0 / std::clamp(p.bpm, 40.0, 300.0);
        const float ramp = (float)(1.0 / (0.005 * sr));   // 5 ms contra clics

        // --- Stutter: repite el ultimo trozo escuchado ---
        for (int c = 0; c < 2; ++c) stRing[c][w] = x[c];
        const int wanted = std::clamp((int)(beat * p.sliceBeats), 64, size - 1);
        if (p.stutter && !stWasOn) {          // captura lo ultimo que sono
            captured = std::min(size - 1, (int)(beat * 2.0));
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < captured; ++i)
                    loop[c][i] = stRing[c][(w - captured + 1 + i + size) % size];
            loopPos = 0;
        }
        if (p.stutter) {
            loopLen = std::min(wanted, std::max(1, captured));
            loopPos %= loopLen;
        }
        stWasOn = p.stutter;
        stMix = std::clamp(stMix + (p.stutter ? ramp : -ramp), 0.f, 1.f);
        if (stMix > 0.f) {
            const int idx = std::max(0, captured - loopLen) + loopPos;
            const int edge = std::max(1, std::min(loopLen / 4, (int)(0.003 * sr)));
            const float env = std::min(1.f, std::min(loopPos, loopLen - 1 - loopPos) / (float)edge);
            for (int c = 0; c < 2; ++c)
                x[c] += stMix * (loop[c][idx] * env - x[c]);
            loopPos = (loopPos + 1) % loopLen;
        }

        // --- Tape stop / arranque ---
        for (int c = 0; c < 2; ++c) tpRing[c][w] = x[c];
        const double secs = std::max(0.05f, p.tapeSeconds);
        if (p.tape && state != Stopping) {
            if (state == Live || state == Joining) { readPos = w; rate = 1.0; }
            state = Stopping;
        } else if (!p.tape && state == Stopping) {
            readPos = w; state = Starting;    // arranca desde el presente
        }
        if (state != Live) {
            const int i0 = (int)readPos, i1 = (i0 + 1) % size;
            const float f = (float)(readPos - i0);
            const float gain = (float)std::min(1.0, rate * 4.0);
            float tape[2];
            for (int c = 0; c < 2; ++c)
                tape[c] = (tpRing[c][i0] + f * (tpRing[c][i1] - tpRing[c][i0])) * gain;
            readPos += rate;
            if (readPos >= size) readPos -= size;
            if (state == Stopping) {
                rate = std::max(0.0, rate - 1.0 / (secs * sr));
            } else if (state == Starting) {
                rate = std::min(1.0, rate + 1.0 / (secs * 0.5 * sr));
                if (rate >= 1.0) { state = Joining; xfade = 0.f; }
            }
            float mix = 0.f;
            if (state == Joining) {
                mix = xfade = std::min(1.f, xfade + ramp);
                if (xfade >= 1.f) state = Live;
            }
            for (int c = 0; c < 2; ++c) x[c] = tape[c] + mix * (x[c] - tape[c]);
        }

        // --- Filtro (SVF) ---
        filt += 0.002f * (p.filter - filt);
        {
            const float a = std::min(1.f, std::fabs(filt));
            const bool low = filt < 0.f;
            double hz = low ? 20000.0 * std::pow(100.0 / 20000.0, a)
                            : 20.0 * std::pow(8000.0 / 20.0, a);
            hz = std::min(hz, sr * 0.45);
            const float g = (float)std::tan(3.14159265358979 * hz / sr);
            const float k = 1.0f;
            const float a1 = 1.f / (1.f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float wet = std::min(1.f, a * 20.f);
            for (int c = 0; c < 2; ++c) {
                const float v3 = x[c] - ic2[c];
                const float v1 = a1 * ic1[c] + a2 * v3;
                const float v2 = ic2[c] + a2 * ic1[c] + a3 * v3;
                ic1[c] = 2.f * v1 - ic1[c];
                ic2[c] = 2.f * v2 - ic2[c];
                const float y = low ? v2 : x[c] - k * v1 - v2;
                x[c] += wet * (y - x[c]);
            }
        }

        // --- Eco a 3/4 de tiempo; al bajar el control la cola sigue sonando ---
        const int d = std::clamp((int)(beat * 0.75), 1, size - 1);
        send += 0.002f * (p.echo - send);
        for (int c = 0; c < 2; ++c) {
            const float tail = delay[c][(w - d + size) % size];
            delay[c][w] = x[c] * send * 0.6f + tail * 0.55f;
            x[c] += tail;
        }

        w = (w + 1) % size;
        l = x[0]; r = x[1];
    }

private:
    enum State { Live, Stopping, Starting, Joining };
    double sr = 44100.0, rate = 1.0, readPos = 0.0;
    int size = 1, w = 0, captured = 0, loopLen = 1, loopPos = 0;
    bool stWasOn = false;
    State state = Live;
    float stMix = 0.f, xfade = 0.f, filt = 0.f, send = 0.f, ic1[2] {}, ic2[2] {};
    std::vector<float> stRing[2], loop[2], tpRing[2], delay[2];
};
