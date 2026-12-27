#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <complex>

namespace pz {
constexpr double kPi = 3.14159265358979323846;
enum Type { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, Tilt };
enum Channel { Stereo, Left, Right, Mid, Side };

struct Settings { int type = Bell; double freq = 1000, gain = 0, q = 0.707; int slope = 1; };

// Filtro SVF TPT (A. Simper): estable al modular parametros.
struct Section {
    double g = 0.1, k = 1, a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0;
    void update() { a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    double tick(double v0, double& s1, double& s2) const {
        double v3 = v0 - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2 * v1 - s1; s2 = 2 * v2 - s2;
        return m0 * v0 + m1 * v1 + m2 * v2;
    }
    std::complex<double> response(double f, double fs) const {
        std::complex<double> s(0, std::tan(kPi * std::min(f, fs * 0.499) / fs) / g);
        return m0 + (m1 * s + m2) / (s * s + k * s + 1.0);
    }
};

struct Design {
    Section sec[4]; int n = 1;
    void set(const Settings& p, double fs) {
        const double f = std::clamp(p.freq, 10.0, fs * 0.49), q = std::max(p.q, 0.05);
        const double A = std::pow(10.0, p.gain / 40.0), g = std::tan(kPi * f / fs);
        const bool cut = p.type == LowCut || p.type == HighCut;
        n = cut ? std::clamp(p.slope, 1, 4) : 1;
        for (int i = 0; i < n; ++i) {
            Section& s = sec[i];
            s.g = g; s.k = 1 / q; s.m0 = 1; s.m1 = 0; s.m2 = 0;
            if (cut) { // Butterworth; Q ajusta la resonancia de la ultima seccion
                double bq = 1 / (2 * std::cos(kPi * (2 * i + 1) / (4.0 * n)));
                if (i == n - 1) bq *= q / 0.707;
                s.k = 1 / bq;
                if (p.type == LowCut) { s.m1 = -s.k; s.m2 = -1; }
                else { s.m0 = 0; s.m2 = 1; }
            }
            else if (p.type == Bell)     { s.k = 1 / (q * A); s.m1 = s.k * (A * A - 1); }
            else if (p.type == LowShelf) { s.g = g / std::sqrt(A); s.m1 = s.k * (A - 1); s.m2 = A * A - 1; }
            else if (p.type == HighShelf || p.type == Tilt) {
                s.g = g * std::sqrt(A); s.m0 = A * A; s.m1 = s.k * (1 - A) * A; s.m2 = 1 - A * A;
                if (p.type == Tilt) { s.m0 /= A; s.m1 /= A; s.m2 /= A; }
            }
            else if (p.type == Notch)    { s.m1 = -s.k; }
            else                         { s.m0 = 0; s.m1 = s.k; } // BandPass
            s.update();
        }
    }
    double magnitude(double f, double fs) const {
        double m = 1;
        for (int i = 0; i < n; ++i) m *= std::abs(sec[i].response(f, fs));
        return m;
    }
};
}
