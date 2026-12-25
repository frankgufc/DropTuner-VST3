#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Time-domain polyphonic shifter: a moving read head over a ring buffer.
// When the delay leaves [minD, maxD] the head jumps to the best-correlated
// segment and crossfades. No allocation after prepare().
class PitchShifter {
public:
    void prepare(double sr) {
        size_t n = 1; while (n < size_t(sr * 0.1)) n <<= 1;
        buf.assign(n, 0.0f); mask = int(n) - 1;
        minD = sr * 0.005; maxD = sr * 0.045;
        jMin = int(sr * 0.008); jMax = int(sr * 0.039);
        fadeLen = int(sr * 0.006); win = int(sr * 0.016);
        latency = int((minD + maxD) * 0.5);
        smooth = 1.0 - std::exp(-1.0 / (sr * 0.015));
        reset();
    }
    void reset() {
        std::fill(buf.begin(), buf.end(), 0.0f);
        w = 0; d = latency; oldD = 0; fade = 0; ratio = target;
    }
    void setSemitones(float st) { target = std::pow(2.0, st / 12.0); }
    int getLatency() const { return latency; }

    float process(float in) {
        buf[w & mask] = in;
        ratio += (target - ratio) * smooth;
        float out;
        if (target == 1.0 && std::abs(ratio - 1.0) < 1e-4) {
            // unison: clean signal at the reported latency
            ratio = 1.0;
            if (fade == 0 && std::abs(d - latency) > 1.0) startJump(latency);
            if (fade == 0) d = latency;
        }
        if (fade > 0) {
            const float g = float(fade) / float(fadeLen);
            out = read(d) * (1.0f - g) + read(oldD) * g;
            oldD += 1.0 - ratio; --fade;
        } else out = read(d);
        d += 1.0 - ratio;
        if (fade == 0 && ratio != 1.0) {
            if (d > maxD) startJump(d - bestJump(int(d), -1));
            else if (d < minD) startJump(d + bestJump(int(d), 1));
        }
        ++w;
        return out;
    }

private:
    void startJump(double newD) { oldD = d; d = newD; fade = fadeLen; }
    float at(int i) const { return buf[i & mask]; }
    float read(double delay) const {
        const double p = double(w) - std::max(delay, 2.0);
        const int i = int(std::floor(p)); const float f = float(p - i);
        const float a = at(i - 1), b = at(i), c = at(i + 1), e = at(i + 2);
        return b + 0.5f * f * (c - a + f * (2*a - 5*b + 4*c - e + f * (3*(b - c) + e - a)));
    }
    // dir -1: jump towards newer samples, +1: towards older
    int bestJump(int delay, int dir) const {
        const int ref = w - delay; int best = jMin; float bestScore = -2.0f;
        for (int j = jMin; j <= jMax; j += 2) {
            const int cand = ref - dir * j; float xy = 0, xx = 1e-9f, yy = 1e-9f;
            for (int k = 0; k < win; k += 2) {
                const float x = at(ref - k), y = at(cand - k);
                xy += x * y; xx += x * x; yy += y * y;
            }
            const float s = xy / std::sqrt(xx * yy);
            if (s > bestScore) { bestScore = s; best = j; }
        }
        return best;
    }
    std::vector<float> buf;
    int mask = 0, w = 0, fade = 0, fadeLen = 1, jMin = 0, jMax = 0, win = 0, latency = 0;
    double d = 0, oldD = 0, minD = 0, maxD = 0, ratio = 1, target = 1, smooth = 1;
};
