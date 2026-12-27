#include "../Source/Vocal.h"
#include <cstdio>
using namespace pz;
static int fails = 0, total = 0;
static void check(bool ok, const char* what, double v = 0) { ++total; if (!ok) { ++fails; std::printf("FALLO %s (%g)\n", what, v); } }
static Params off() { Params p; p.eqOn = p.deessOn = p.compOn = p.limitOn = false; return p; }
static std::vector<float> run(const Params& p, double f, double amp, double fs, int n) {
    VocalChain c; c.prepare(fs, p);
    std::vector<float> L(size_t(n), 0.f), R;
    for (int i = 0; i < n; ++i) L[size_t(i)] = float(amp * std::sin(2 * kPi * f * i / fs));
    R = L;
    for (int i = 0; i < n; i += 128) { int m = std::min(128, n - i); c.processMain(&L[size_t(i)], &R[size_t(i)], m); c.processLimiter(&L[size_t(i)], &R[size_t(i)], m); }
    return L;
}
static double level(const std::vector<float>& x) { // dB pico de la segunda mitad
    double m = 0; for (size_t i = x.size() / 2; i < x.size(); ++i) m = std::max(m, double(std::abs(x[i]))); return toDb(m);
}
int main() {
    const double fs = 48000; const int n = 48000;
    check(std::abs(level(run(off(), 1000, .5, fs, n)) - toDb(.5)) < .01, "todo apagado = sin cambios");
    Params p = off(); p.gateOn = true;
    double v = level(run(p, 500, .001, fs, n)); check(v < -88, "gate atenua ruido", v);
    v = level(run(p, 500, .5, fs, n));          check(std::abs(v - toDb(.5)) < .1, "gate deja pasar voz", v);
    p = off(); p.deessOn = true;
    v = level(run(p, 9000, .5, fs, n));         check(v < toDb(.5) - 4, "de-esser reduce 9 kHz", v);
    v = level(run(p, 300, .5, fs, n));          check(std::abs(v - toDb(.5)) < .3, "de-esser respeta 300 Hz", v);
    p = off(); p.compOn = true; p.ratio = 4; p.thr = -20; p.attack = .1; p.release = 1000;
    v = level(run(p, 1000, 1.0, fs, n));        check(std::abs(v + 15) < .6, "compresor 4:1 da -15 dB", v);
    p = off(); p.satOn = true; p.satMix = 100; p.drive = 18;
    v = level(run(p, 1000, 1.0, fs, n));        check(v < -17, "saturacion limita", v);
    p = off(); p.delayOn = true; p.time = 100; p.delayMix = 50; p.feedback = 0;
    {
        VocalChain c; c.prepare(fs, p); std::vector<float> L(9600, 0.f), R(9600, 0.f); L[0] = R[0] = 1;
        c.processMain(L.data(), R.data(), 9600);
        check(std::abs(L[4800] - .5f) < .01f && std::abs(L[2400]) < .001f, "eco a 100 ms", L[4800]);
    }
    p = off(); p.limitOn = true; p.input = 24; p.ceiling = -3;
    { auto y = run(p, 200, 1.0, fs, n); double m = 0; for (float s : y) m = std::max(m, double(std::abs(s))); check(toDb(m) <= -2.99, "limitador respeta techo", toDb(m)); }
    for (double r : { 44100.0, 96000.0, 192000.0 }) {
        Params q; q.gateOn = q.satOn = q.delayOn = true; q.input = 18; q.feedback = 90; q.time = 1500; q.hpf = 300; q.air = 12; q.dsFreq = 12000;
        bool ok = true; for (float s : run(q, 3000, 1.0, r, int(r))) ok = ok && std::isfinite(s) && std::abs(s) <= 1.0f;
        check(ok, "estable con valores extremos", r);
    }
    std::printf("%d/%d pruebas correctas\n", total - fails, total);
    return fails ? 1 : 0;
}
