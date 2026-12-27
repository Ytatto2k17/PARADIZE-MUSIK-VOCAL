#pragma once
#include "DSP.h"
#include <vector>

// Cadena vocal en C++ puro. La reverb (JUCE) va entre processMain y processLimiter.
namespace pz {
struct Params {
    double input = 0, output = 0;
    bool gateOn = false, eqOn = true, deessOn = true, compOn = true, satOn = false, delayOn = false, limitOn = true;
    double gateThr = -50, gateRange = 30;
    double hpf = 80, body = 0, nasal = 0, presence = 0, air = 0;
    double dsFreq = 6500, dsThr = -30, dsMax = 8;
    double thr = -18, ratio = 3, attack = 8, release = 120, makeup = 0, compMix = 100;
    double drive = 3, satMix = 50;
    double time = 250, feedback = 25, delayMix = 15;
    double ceiling = -1;
};
inline double fromDb(double d) { return std::pow(10.0, d / 20.0); }
inline double toDb(double x) { return 20.0 * std::log10(x + 1e-12); }

struct Follower { // envolvente con ataque y relajacion
    double env = 0, a = 0, r = 0;
    void set(double atkMs, double relMs, double fs) {
        a = std::exp(-1.0 / (0.001 * atkMs * fs)); r = std::exp(-1.0 / (0.001 * relMs * fs));
    }
    double tick(double x) { const double c = x > env ? a : r; return env = c * env + (1 - c) * x; }
};

class VocalChain {
public:
    double deessReduction = 0, compReduction = 0; // dB, para los medidores

    void prepare(double sampleRate, const Params& start) {
        fs = sampleRate;
        line[0].assign(size_t(fs * 1.6), 0.0f); line[1] = line[0]; pos = 0;
        gateEnv = {}; dsEnv = {}; compEnv = {};
        for (auto& f : s1) for (auto& c : f) c[0] = c[1] = 0;
        for (auto& f : s2) for (auto& c : f) c[0] = c[1] = 0;
        dsA[0] = dsA[1] = dsB[0] = dsB[1] = sh1[0] = sh1[1] = sh2[0] = sh2[1] = 0; lp[0] = lp[1] = 0;
        gateGain = 1; limGain = 1; set(start);
        cur = target; time = p.time;
    }
    void set(const Params& n) {
        p = n;
        const Settings eq[5] = { { LowCut, p.hpf, 0, .707, 1 }, { Bell, 200, p.body, .9, 1 },
            { Bell, 1000, p.nasal, 1.4, 1 }, { Bell, 3500, p.presence, .9, 1 }, { HighShelf, 11000, p.air, .707, 1 } };
        for (int i = 0; i < 5; ++i) band[i].set(eq[i], fs);
        split.set({ LowCut, p.dsFreq, 0, .707, 1 }, fs);
        gateEnv.set(1, 120, fs); dsEnv.set(0.5, 60, fs); compEnv.set(p.attack, p.release, fs);
        target = { fromDb(p.input), fromDb(p.output), double(p.gateOn), double(p.eqOn), double(p.deessOn),
                   double(p.compOn), double(p.satOn), double(p.delayOn), double(p.limitOn) };
    }
    void processMain(float* L, float* R, int n) {
        const double k = 1 - std::exp(-1.0 / (0.01 * fs)), slow = 1 - std::exp(-1.0 / (0.1 * fs));
        const double gk = 1 - std::exp(-1.0 / (0.005 * fs));
        const int size = int(line[0].size());
        deessReduction = compReduction = 0;
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j < 9; ++j) cur[size_t(j)] += k * (target[size_t(j)] - cur[size_t(j)]);
            double x[2] = { L[i] * cur[0], R[i] * cur[0] };
            // puerta de ruido
            const double lvl = gateEnv.tick(std::max(std::abs(x[0]), std::abs(x[1])));
            gateGain += gk * ((toDb(lvl) < p.gateThr ? fromDb(-p.gateRange) : 1.0) - gateGain);
            for (double& v : x) v *= 1 + cur[2] * (gateGain - 1);
            // EQ
            for (int c = 0; c < 2; ++c) {
                double y = x[c];
                for (int b = 0; b < 5; ++b) y = band[b].sec[0].tick(y, s1[b][0][c], s2[b][0][c]);
                x[c] += cur[3] * (y - x[c]);
            }
            // de-esser: shelf de agudos dinamico, detectado por encima de dsFreq
            const double hi[2] = { split.sec[0].tick(x[0], dsA[0], dsB[0]), split.sec[0].tick(x[1], dsA[1], dsB[1]) };
            const double s = dsEnv.tick(std::max(std::abs(hi[0]), std::abs(hi[1])));
            const double ds = std::clamp(toDb(s) - p.dsThr, 0.0, p.dsMax);
            if (i % 16 == 0) shelf.set({ HighShelf, p.dsFreq * 0.8, -ds, .707, 1 }, fs); // solo atenua agudos
            for (int c = 0; c < 2; ++c) x[c] += cur[4] * (shelf.sec[0].tick(x[c], sh1[c], sh2[c]) - x[c]);
            deessReduction = std::max(deessReduction, ds * cur[4]);
            // compresor (estereo enlazado, con mezcla paralela)
            const double e = compEnv.tick(std::max(std::abs(x[0]), std::abs(x[1])));
            const double gr = std::max(0.0, toDb(e) - p.thr) * (1 - 1 / p.ratio);
            const double wet = fromDb(p.makeup - gr), m = cur[5] * p.compMix / 100;
            for (double& v : x) v += m * (v * wet - v);
            compReduction = std::max(compReduction, gr * cur[5]);
            // saturacion (ganancia unidad en senales pequenas)
            const double d = fromDb(p.drive), sm = cur[6] * p.satMix / 100;
            for (double& v : x) v += sm * (std::tanh(d * v) / d - v);
            // delay
            time += slow * (p.time - time);
            double rp = pos - std::clamp(time * 0.001 * fs, 1.0, size - 2.0);
            if (rp < 0) rp += size;
            const int i0 = int(rp) % size, i1 = (i0 + 1) % size; const double fr = rp - std::floor(rp);
            for (int c = 0; c < 2; ++c) {
                const double echo = line[c][size_t(i0)] * (1 - fr) + line[c][size_t(i1)] * fr;
                lp[c] += 0.4 * (echo - lp[c]);
                line[c][size_t(pos)] = float(x[c] * cur[7] + lp[c] * p.feedback / 100);
                x[c] += echo * p.delayMix / 100 * cur[7];
            }
            pos = (pos + 1) % size;
            L[i] = float(x[0]); R[i] = float(x[1]);
        }
    }
    // limitador de pico de muestra: sin latencia (no es True Peak)
    void processLimiter(float* L, float* R, int n) {
        const double rel = 1 - std::exp(-1.0 / (0.08 * fs)), c = fromDb(p.ceiling);
        for (int i = 0; i < n; ++i) {
            double l = L[i] * cur[1], r = R[i] * cur[1];
            const double peak = std::max(std::abs(l), std::abs(r)), need = peak > c ? c / peak : 1.0;
            limGain = need < limGain ? need : limGain + rel * (need - limGain);
            const double g = 1 + cur[8] * (limGain - 1);
            L[i] = float(l * g); R[i] = float(r * g);
        }
    }
private:
    double fs = 44100, gateGain = 1, limGain = 1, time = 250;
    Params p; Design band[5], split, shelf; Follower gateEnv, dsEnv, compEnv;
    double s1[5][1][2] {}, s2[5][1][2] {}, dsA[2] {}, dsB[2] {}, sh1[2] {}, sh2[2] {}, lp[2] {};
    std::array<double, 9> cur {}, target {};
    std::vector<float> line[2]; int pos = 0;
};
}
