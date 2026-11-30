// A rough test mix (kick, bass, chord, hats, some stereo width) for demo mode and the render tool.
#pragma once
#include <cmath>
#include <random>

namespace mr {

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// a rough "mix": kick, bass, a chord, hats-like noise, a little stereo width
struct DemoMix {
    double fs, t = 0;
    std::mt19937 rng{3};
    std::normal_distribution<float> nd{0.0f, 1.0f};
    double b0 = 0, b1 = 0, b2 = 0, hpL = 0, hpR = 0;
    explicit DemoMix(double s) : fs(s) {}
    void next(float& l, float& r) {
        const double beat = std::fmod(t, 0.5);
        const double kick = std::exp(-beat * 14) * std::sin(2 * M_PI * (50 + 90 * std::exp(-beat * 30)) * t);
        const double bass = 0.35 * std::sin(2 * M_PI * 55 * t) * (0.6 + 0.4 * std::sin(2 * M_PI * 0.5 * t));
        const double sec = std::fmod(t, 8.0);
        const double swell = sec < 4 ? 0.5 : 0.85;   // a louder chorus every other 4 s
        const double chord = 0.12 * swell * (std::sin(2 * M_PI * 220 * t) + std::sin(2 * M_PI * 277.2 * t) + std::sin(2 * M_PI * 329.6 * t));
        // pink-ish noise (Paul Kellet's economy filter)
        const double w = nd(rng);
        b0 = 0.99765 * b0 + w * 0.0990460;
        b1 = 0.96300 * b1 + w * 0.2965164;
        b2 = 0.57000 * b2 + w * 1.0526913;
        const double pink = (b0 + b1 + b2 + w * 0.1848) * 0.02;
        const double hatEnv = std::exp(-std::fmod(t, 0.25) * 40);
        const double hL = nd(rng), hR = nd(rng);
        hpL = 0.6 * (hpL + hL) - 0.6 * hL;   // crude high pass for the hats
        hpR = 0.6 * (hpR + hR) - 0.6 * hR;
        const double mid = 0.55 * kick + bass + chord;
        l = static_cast<float>(0.6 * (mid + pink + 0.18 * hatEnv * hL + 0.05 * std::sin(2 * M_PI * 660 * t)));
        r = static_cast<float>(0.6 * (mid + 0.8 * pink + 0.18 * hatEnv * hR));
        t += 1.0 / fs;
    }
};

}  // namespace mr
