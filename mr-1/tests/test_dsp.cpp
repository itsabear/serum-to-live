// MR-1 measuring core tests. Signals are generated here: the sine sequences
// follow the EBU Tech 3341 (loudness) and Tech 3342 (LRA) test cases.
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "mr/dsp.hpp"

static int failures = 0, checks = 0;

static void check(const char* name, double got, double want, double tol) {
    ++checks;
    const bool ok = std::abs(got - want) <= tol;
    if (!ok) ++failures;
    std::printf("%s  %-46s got %8.2f  want %8.2f +-%.2f\n", ok ? "PASS" : "FAIL", name, got, want, tol);
}

static void checkTrue(const char* name, bool cond) {
    ++checks;
    if (!cond) ++failures;
    std::printf("%s  %s\n", cond ? "PASS" : "FAIL", name);
}

struct Seg { double dbfs, seconds; };

static constexpr double kFs = 48000.0;

// stereo sine segments at 997 Hz (the 3341 test frequency), fed in 512-sample blocks
static void feedSine(mr::Meter& m, const std::vector<Seg>& segs, double freq = 997.0, bool invertRight = false) {
    std::vector<float> l(512), r(512);
    double phase = 0;
    const double inc = 2 * M_PI * freq / kFs;
    for (const auto& s : segs) {
        const double a = std::pow(10.0, s.dbfs / 20.0);
        long total = std::lround(s.seconds * kFs);
        while (total > 0) {
            const int n = static_cast<int>(std::min<long>(512, total));
            for (int i = 0; i < n; ++i) {
                const float v = static_cast<float>(a * std::sin(phase));
                phase += inc;
                l[i] = v;
                r[i] = invertRight ? -v : v;
            }
            const float* ch[2] = {l.data(), r.data()};
            m.process(ch, 2, n);
            total -= n;
        }
    }
}

static float integrated(const std::vector<Seg>& segs) {
    mr::Meter m;
    m.prepare(kFs, 2);
    feedSine(m, segs);
    return m.loudness().integrated();
}

static float lra(const std::vector<Seg>& segs) {
    mr::Meter m;
    m.prepare(kFs, 2);
    feedSine(m, segs);
    return m.loudness().range();
}

int main() {
    std::printf("-- loudness, EBU Tech 3341 style cases (997 Hz stereo sine)\n");
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-23, 20}});
        check("case 1  -23 dBFS: momentary", m.loudness().momentary(), -23.0, 0.1);
        check("case 1  -23 dBFS: short-term", m.loudness().shortTerm(), -23.0, 0.1);
        check("case 1  -23 dBFS: integrated", m.loudness().integrated(), -23.0, 0.1);
    }
    check("case 2  -33 dBFS: integrated", integrated({{-33, 20}}), -33.0, 0.1);
    check("case 3  -36/-23/-36: integrated (relative gate)", integrated({{-36, 10}, {-23, 60}, {-36, 10}}), -23.0, 0.1);
    check("case 4  -72/-36/-23/-36/-72: integrated", integrated({{-72, 10}, {-36, 10}, {-23, 60}, {-36, 10}, {-72, 10}}), -23.0, 0.1);
    check("case 5  -26/-20/-26: integrated", integrated({{-26, 20}, {-20, 20.1}, {-26, 20}}), -23.0, 0.1);
    {
        // other sample rates use the same K-weighting derivation
        for (double fs : {44100.0, 96000.0}) {
            mr::Loudness L;
            L.prepare(fs, 2);
            std::vector<float> x(static_cast<size_t>(fs * 20));
            const double a = std::pow(10.0, -23.0 / 20.0);
            for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(a * std::sin(2 * M_PI * 997.0 * i / fs));
            const float* ch[2] = {x.data(), x.data()};
            L.process(ch, 2, static_cast<int>(x.size()));
            char name[64];
            std::snprintf(name, sizeof name, "case 1 at %.1f kHz: integrated", fs / 1000);
            check(name, L.integrated(), -23.0, 0.1);
        }
    }

    std::printf("-- loudness range, EBU Tech 3342 style cases\n");
    check("LRA case 1  -20/-30", lra({{-20, 20}, {-30, 20}}), 10.0, 1.0);
    check("LRA case 2  -20/-15", lra({{-20, 20}, {-15, 20}}), 5.0, 1.0);
    check("LRA case 3  -40/-20", lra({{-40, 20}, {-20, 20}}), 20.0, 1.0);
    check("LRA case 4  -50/-35/-20/-35/-50", lra({{-50, 20}, {-35, 20}, {-20, 20}, {-35, 20}, {-50, 20}}), 15.0, 1.0);

    std::printf("-- true peak\n");
    {
        // fs/4 sine at 45 degrees: every sample lands at 0.707 of the real peak
        mr::Meter m;
        m.prepare(kFs, 2);
        const double a = 0.5;
        std::vector<float> x(48000);
        for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(a * std::sin(M_PI / 2 * i + M_PI / 4));
        const float* ch[2] = {x.data(), x.data()};
        m.process(ch, 2, static_cast<int>(x.size()));
        mr_frame_t f{};
        m.latest(f);
        check("12 kHz at 45 deg: true peak (dBTP)", f.tp_max, 20 * std::log10(a), 0.3);
        check("12 kHz at 45 deg: sample peak (dBFS)", f.peak_l, 20 * std::log10(a * std::sqrt(0.5)), 0.05);
    }
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-6, 2}}, 1000.0);
        mr_frame_t f{};
        m.latest(f);
        check("1 kHz -6 dBFS: true peak", f.tp_max, -6.0, 0.1);
    }

    std::printf("-- level meters (1 kHz sine, -10 dBFS, after 2 s)\n");
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-10, 2}}, 1000.0);
        mr_frame_t f{};
        m.latest(f);
        check("sample peak", f.peak_l, -10.0, 0.05);
        check("RMS (sine = peak - 3 dB)", f.rms_l, -13.01, 0.2);
        check("VU (RMS-equivalent)", f.vu_l, -13.01, 0.3);
        check("PPM (quasi-peak)", f.ppm_l, -10.0, 0.5);
    }

    std::printf("-- correlation\n");
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-10, 1}}, 440.0);
        mr_frame_t f{};
        m.latest(f);
        check("mono: +1", f.corr, 1.0, 0.01);
    }
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-10, 1}}, 440.0, true);
        mr_frame_t f{};
        m.latest(f);
        check("polarity flipped: -1", f.corr, -1.0, 0.01);
    }
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        std::mt19937 rng(1);
        std::normal_distribution<float> nd(0.0f, 0.1f);
        std::vector<float> l(48000), r(48000);
        for (int i = 0; i < 48000; ++i) { l[i] = nd(rng); r[i] = nd(rng); }
        const float* ch[2] = {l.data(), r.data()};
        m.process(ch, 2, 48000);
        mr_frame_t f{};
        m.latest(f);
        check("independent noise: about 0", f.corr, 0.0, 0.1);
    }

    std::printf("-- RTA (1 kHz sine, -20 dBFS)\n");
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        feedSine(m, {{-20, 1}}, 1000.0);
        mr_frame_t f{};
        m.latest(f);
        check("1 kHz band", f.rta[17], -20.0, 1.0);
        checkTrue("500 Hz and 2 kHz bands at least 40 dB lower", f.rta[14] < -60 && f.rta[20] < -60);
    }

    std::printf("-- frames\n");
    {
        mr::Meter m;
        m.prepare(kFs, 2);
        mr_frame_t f{};
        checkTrue("no frame before audio", !m.latest(f));
        feedSine(m, {{-20, 1}}, 1000.0);
        checkTrue("about 60 frames per second", m.latest(f) && f.seq >= 59 && f.seq <= 61);
        m.requestReset();
        feedSine(m, {{-40, 0.5}}, 1000.0);
        checkTrue("reset clears the true-peak hold", m.latest(f) && f.tp_max < -35);
    }

    std::printf("\n%d of %d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
