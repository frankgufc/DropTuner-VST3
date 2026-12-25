#include "../Source/PitchShifter.h"
#include <chrono>
#include <cstdio>
int main() {
    const double sr = 48000, pi = 3.14159265358979;
    const double notes[] = {73.42, 110.0, 146.83};           // D2 A2 D3
    for (int st : {-2, -5, -7, 2}) {
        PitchShifter p; p.prepare(sr); p.setSemitones(float(st)); p.reset();
        std::vector<float> out;
        auto t0 = std::chrono::steady_clock::now();
        for (int n = 0; n < sr * 4; ++n) {
            float x = 0; for (double f : notes) x += 0.25f * float(std::sin(2*pi*f*n/sr));
            out.push_back(p.process(x));
        }
        double cpu = std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count() / 4 * 100;
        printf("shift %+d, latency %.1f ms, cpu %.2f%%:", st, p.getLatency()/sr*1000, cpu);
        for (double f : notes) {
            const double want = f * std::pow(2.0, st/12.0); double best = 0, bf = 0;
            for (double g = want*0.97; g <= want*1.03; g += want*0.0005) {
                double re = 0, im = 0;
                for (size_t n = size_t(sr); n < out.size(); ++n) { re += out[n]*std::cos(2*pi*g*n/sr); im += out[n]*std::sin(2*pi*g*n/sr); }
                const double m = std::hypot(re, im) * 2 / (out.size() - sr);
                if (m > best) { best = m; bf = g; }
            }
            printf("  %.1fHz err %+.0fc amp %.2f", want, 1200*std::log2(bf/want), best/0.25);
        }
        printf("\n");
    }
}
