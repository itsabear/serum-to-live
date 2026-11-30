#include "mr/dsp.hpp"

#include <algorithm>
#include <cstring>

extern "C" const float mr_rta_centres[MR_RTA_BANDS] = {
    20, 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630,
    800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000};

namespace mr {

static constexpr double kPi = 3.14159265358979323846;

// =================================================================== Loudness
void Loudness::kWeighting(double fs, Biquad& shelf, Biquad& hp) {
    // Coefficients for any sample rate, after BS.1770 annex 1 (same derivation as libebur128).
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / fs);
        const double Vh = std::pow(10.0, G / 20.0);
        const double Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelf.b1 = 2.0 * (K * K - Vh) / a0;
        shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2.0 * (K * K - 1.0) / a0;
        shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(kPi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
        hp.a1 = 2.0 * (K * K - 1.0) / a0;
        hp.a2 = (1.0 - K / Q + K * K) / a0;
    }
    shelf.reset();
    hp.reset();
}

void Loudness::prepare(double sampleRate, int channels) {
    fs_ = sampleRate;
    channels_ = std::clamp(channels, 1, 8);
    for (int c = 0; c < 8; ++c) kWeighting(fs_, shelf_[c], hp_[c]);
    subLen_ = std::max(1, static_cast<int>(std::lround(fs_ * 0.1)));
    subPos_ = 0;
    subSum_.fill(0);
    ring_.assign(30, 0.0);
    ringPos_ = ringFill_ = 0;
    blocks400_.clear();
    blocks400_.reserve(144000);   // 4 hours of 100 ms hops, no allocation on the audio thread
    blocks3s_.clear();
    blocks3s_.reserve(144000);
    momentary_ = shortTerm_ = MR_DB_NONE;
}

void Loudness::resetIntegrated() {
    blocks400_.clear();
    blocks3s_.clear();
}

void Loudness::process(const float* const* ch, int numCh, int n) {
    const int nc = std::min(numCh, channels_);
    for (int i = 0; i < n; ++i) {
        for (int c = 0; c < nc; ++c) {
            const double y = hp_[c].process(shelf_[c].process(ch[c][i]));
            subSum_[c] += y * y;
        }
        if (++subPos_ == subLen_) closeSubBlock();
    }
}

void Loudness::closeSubBlock() {
    double e = 0;
    for (int c = 0; c < channels_; ++c) e += subSum_[c] / subLen_;   // G = 1.0 for L, R (and C)
    subSum_.fill(0);
    subPos_ = 0;

    ring_[ringPos_] = e;
    ringPos_ = (ringPos_ + 1) % 30;
    ringFill_ = std::min(ringFill_ + 1, 30);

    auto meanOfLast = [&](int count) {
        double s = 0;
        for (int k = 1; k <= count; ++k) s += ring_[(ringPos_ - k + 30) % 30];
        return s / count;
    };
    if (ringFill_ >= 4) {
        const double m = meanOfLast(4);
        momentary_ = energyToLufs(m);
        if (blocks400_.size() < blocks400_.capacity()) blocks400_.push_back(m);
    }
    if (ringFill_ >= 30) {
        const double s = meanOfLast(30);
        shortTerm_ = energyToLufs(s);
        if (blocks3s_.size() < blocks3s_.capacity()) blocks3s_.push_back(s);
    }
}

static const double kAbsGate = std::pow(10.0, (-70.0 + 0.691) / 10.0);   // -70 LUFS as energy

float Loudness::integrated() {
    double sum = 0;
    size_t cnt = 0;
    for (double e : blocks400_) if (e > kAbsGate) { sum += e; ++cnt; }
    if (cnt == 0) return MR_DB_NONE;
    const double rel = (sum / cnt) * 0.1;   // -10 LU
    double sum2 = 0;
    size_t cnt2 = 0;
    for (double e : blocks400_) if (e > kAbsGate && e > rel) { sum2 += e; ++cnt2; }
    return cnt2 ? energyToLufs(sum2 / cnt2) : MR_DB_NONE;
}

float Loudness::range() {
    double sum = 0;
    size_t cnt = 0;
    for (double e : blocks3s_) if (e > kAbsGate) { sum += e; ++cnt; }
    if (cnt < 2) return 0.0f;
    const double rel = (sum / cnt) * 0.01;   // -20 LU
    std::vector<float> v;
    v.reserve(cnt);
    for (double e : blocks3s_) if (e > kAbsGate && e > rel) v.push_back(energyToLufs(e));
    if (v.size() < 2) return 0.0f;
    std::sort(v.begin(), v.end());
    auto pct = [&](double p) { return v[static_cast<size_t>(std::lround(p * (v.size() - 1)))]; };
    return pct(0.95) - pct(0.10);
}

// =================================================================== True peak
void TruePeak::prepare(double /*sampleRate*/) {
    // 96-tap windowed-sinc prototype, 4 phases, cutoff 0.9 x the input Nyquist.
    const int N = kPhases * kTaps;
    const double centre = (N - 1) / 2.0, fc = 0.9, beta = 7.0;
    auto i0 = [](double x) {  // modified Bessel I0
        double s = 1, t = 1;
        for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    };
    std::vector<double> proto(N);
    for (int n = 0; n < N; ++n) {
        const double t = (n - centre) / kPhases;
        const double x = kPi * fc * t;
        const double sinc = std::abs(x) < 1e-12 ? 1.0 : std::sin(x) / x;
        const double r = (n - centre) / centre;
        const double win = i0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0(beta);
        proto[n] = sinc * win;
    }
    for (int p = 0; p < kPhases; ++p) {
        double s = 0;
        for (int k = 0; k < kTaps; ++k) s += proto[p + kPhases * k];
        for (int k = 0; k < kTaps; ++k) h_[p][k] = static_cast<float>(proto[p + kPhases * k] / s);
    }
    reset();
}

void TruePeak::reset() {
    hist_.fill(0);
    pos_ = 0;
}

float TruePeak::process(const float* x, int n) {
    float mx = 0;
    for (int i = 0; i < n; ++i) {
        hist_[pos_] = x[i];
        for (int p = 0; p < kPhases; ++p) {
            float acc = 0;
            int idx = pos_;
            for (int k = 0; k < kTaps; ++k) {
                acc += h_[p][k] * hist_[idx];
                idx = idx == 0 ? kTaps - 1 : idx - 1;
            }
            mx = std::max(mx, std::abs(acc));
        }
        pos_ = (pos_ + 1) % kTaps;
    }
    return mx;
}

// =================================================================== RTA
void Rta::prepare(double sampleRate) {
    fs_ = sampleRate;
    ring_.assign(kN, 0.0f);
    window_.resize(kN);
    buf_.resize(kN);
    windowPower_ = 0;
    for (int i = 0; i < kN; ++i) {
        window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * kPi * i / (kN - 1)));
        windowPower_ += static_cast<double>(window_[i]) * window_[i];
    }
    pos_ = sinceLast_ = 0;
    bands_.fill(MR_DB_NONE);
    fresh_ = false;
}

void Rta::push(float x) {
    ring_[pos_] = x;
    pos_ = (pos_ + 1) % kN;
    if (++sinceLast_ >= kHop) {
        sinceLast_ = 0;
        analyse();
    }
}

bool Rta::take(float out[MR_RTA_BANDS]) {
    if (!fresh_) return false;
    std::copy(bands_.begin(), bands_.end(), out);
    fresh_ = false;
    return true;
}

void Rta::fft(std::vector<std::complex<float>>& a) {
    const int n = static_cast<int>(a.size());
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = -2 * kPi / len;
        const std::complex<float> wl(static_cast<float>(std::cos(ang)), static_cast<float>(std::sin(ang)));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1, 0);
            for (int k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

void Rta::analyse() {
    for (int i = 0; i < kN; ++i) buf_[i] = {ring_[(pos_ + i) % kN] * window_[i], 0.0f};
    fft(buf_);
    const double df = fs_ / kN;
    const double norm = 2.0 / (static_cast<double>(kN) * windowPower_);
    for (int b = 0; b < MR_RTA_BANDS; ++b) {
        const double fc = mr_rta_centres[b];
        const double lo = fc / std::pow(2.0, 1.0 / 6.0) / df, hi = fc * std::pow(2.0, 1.0 / 6.0) / df;
        double p = 0;
        const int k0 = std::max(1, static_cast<int>(std::floor(lo)));
        const int k1 = std::min(kN / 2 - 1, static_cast<int>(std::ceil(hi)));
        for (int k = k0; k <= k1; ++k) {
            const double overlap = std::min(hi, k + 0.5) - std::max(lo, k - 0.5);
            if (overlap > 0) p += std::norm(buf_[k]) * std::min(1.0, overlap);
        }
        const double ms = p * norm;                      // mean square in the band
        bands_[b] = ms > 0 ? static_cast<float>(10.0 * std::log10(2.0 * ms)) : MR_DB_NONE;   // 0 dB = full-scale sine
        if (bands_[b] < -120.0f) bands_[b] = -120.0f;
    }
    fresh_ = true;
}

// =================================================================== Meter
void Meter::prepare(double sampleRate, int maxChannels) {
    fs_ = sampleRate;
    publishEvery_ = std::max(1, static_cast<int>(std::lround(fs_ / 60.0)));
    sincePublish_ = 0;
    loud_.prepare(fs_, std::clamp(maxChannels, 1, 2));
    for (auto& t : tp_) t.prepare(fs_);
    rta_.prepare(fs_);
    pk_[0] = pk_[1] = tpk_[0] = tpk_[1] = 0;
    tpMax_ = 0;
    rmsMs_[0] = rmsMs_[1] = 0;
    rmsCoef_ = std::exp(-1.0 / (fs_ * 0.3));
    vuY_[0] = vuY_[1] = vuV_[0] = vuV_[1] = 0;
    vuW_ = 14.0;   // rad/s with zeta 0.81: about 300 ms to 99 %, 1.3 % overshoot
    ppm_[0] = ppm_[1] = 0;
    ppmAtt_ = 1.0 - std::exp(-1.0 / (fs_ * 0.0017));
    ppmRel_ = std::pow(10.0, -20.0 / (20.0 * 1.7 * fs_));   // 20 dB in 1.7 s
    cLR_ = cLL_ = cRR_ = 0;
    corrCoef_ = std::exp(-1.0 / (fs_ * 0.3));
    for (auto& g : gonio_) g = {0, 0};
    gonioPos_ = 0;
    gonioDecim_ = std::max(1, static_cast<int>(std::ceil(fs_ / 60.0 / MR_GONIO_POINTS)));
    gonioSkip_ = 0;
    rtaBands_.fill(MR_DB_NONE);
}

void Meter::process(const float* const* ch, int numCh, int n) {
    if (numCh <= 0 || n <= 0) return;
    if (resetRequested_.exchange(false)) {
        loud_.resetIntegrated();
        tpMax_ = 0;
        tpk_[0] = tpk_[1] = 0;   // the frame in progress must not carry the old peak over
        for (auto& t : tp_) t.reset();   // nor the oversampler's 24-sample memory
        slowCount_ = 12;         // refresh integrated / LRA on the next frame
    }
    const float* L = ch[0];
    const float* R = numCh > 1 ? ch[1] : ch[0];
    const float* lr[2] = {L, R};

    int done = 0;
    while (done < n) {
        const int chunk = std::min(n - done, publishEvery_ - sincePublish_);
        const float* part[2] = {L + done, R + done};
        loud_.process(part, numCh > 1 ? 2 : 1, chunk);
        for (int c = 0; c < 2; ++c) tpk_[c] = std::max(tpk_[c], tp_[c].process(lr[c] + done, chunk));

        const double dt = 1.0 / fs_;
        for (int i = done; i < done + chunk; ++i) {
            const double x[2] = {L[i], R[i]};
            for (int c = 0; c < 2; ++c) {
                const double a = std::abs(x[c]);
                pk_[c] = std::max(pk_[c], static_cast<float>(a));
                rmsMs_[c] = rmsCoef_ * rmsMs_[c] + (1.0 - rmsCoef_) * x[c] * x[c];
                const double in = a * 1.1107207345;   // average-responding, reads RMS for a sine
                vuV_[c] += (vuW_ * vuW_ * (in - vuY_[c]) - 2.0 * vuZeta_ * vuW_ * vuV_[c]) * dt;
                vuY_[c] += vuV_[c] * dt;
                if (a > ppm_[c]) ppm_[c] += (a - ppm_[c]) * ppmAtt_;
                else ppm_[c] *= ppmRel_;
            }
            cLR_ = corrCoef_ * cLR_ + (1 - corrCoef_) * x[0] * x[1];
            cLL_ = corrCoef_ * cLL_ + (1 - corrCoef_) * x[0] * x[0];
            cRR_ = corrCoef_ * cRR_ + (1 - corrCoef_) * x[1] * x[1];
            const float mono = static_cast<float>(0.5 * (x[0] + x[1]));
            rta_.push(mono);
            if (++gonioSkip_ >= gonioDecim_) {
                gonioSkip_ = 0;
                auto q = [](double v) { return static_cast<int8_t>(std::clamp(std::lround(v * 127.0), -127L, 127L)); };
                gonio_[gonioPos_] = {q(0.5 * (x[0] - x[1])), q(0.5 * (x[0] + x[1]))};
                gonioPos_ = (gonioPos_ + 1) % MR_GONIO_POINTS;
            }
        }
        done += chunk;
        sincePublish_ += chunk;
        if (sincePublish_ >= publishEvery_) {
            sincePublish_ = 0;
            publish();
        }
    }
}

void Meter::publish() {
    mr_frame_t f{};
    f.version = MR_FRAME_VERSION;
    f.seq = ++frameSeq_;
    f.sample_rate = static_cast<float>(fs_);
    f.lufs_m = loud_.momentary();
    f.lufs_s = loud_.shortTerm();
    // integrated and LRA are O(n); refresh them 5 times a second
    if (++slowCount_ >= 12 || f.seq < 3) {
        slowCount_ = 0;
        lastI_ = loud_.integrated();
        lastLra_ = loud_.range();
    }
    f.lufs_i = lastI_;
    f.lra = lastLra_;
    tpMax_ = std::max({tpMax_, tpk_[0], tpk_[1]});
    f.tp_l = toDb(tpk_[0]);
    f.tp_r = toDb(tpk_[1]);
    f.tp_max = toDb(tpMax_);
    f.peak_l = toDb(pk_[0]);
    f.peak_r = toDb(pk_[1]);
    f.rms_l = toDb(std::sqrt(rmsMs_[0]));
    f.rms_r = toDb(std::sqrt(rmsMs_[1]));
    f.vu_l = toDb(std::max(0.0, vuY_[0]));
    f.vu_r = toDb(std::max(0.0, vuY_[1]));
    f.ppm_l = toDb(ppm_[0]);
    f.ppm_r = toDb(ppm_[1]);
    const double den = std::sqrt(cLL_ * cRR_);
    f.corr = den > 1e-9 ? static_cast<float>(std::clamp(cLR_ / den, -1.0, 1.0)) : 0.0f;
    float bands[MR_RTA_BANDS];
    if (rta_.take(bands)) std::copy(bands, bands + MR_RTA_BANDS, rtaBands_.begin());
    std::copy(rtaBands_.begin(), rtaBands_.end(), f.rta);
    f.gonio_count = MR_GONIO_POINTS;
    for (int i = 0; i < MR_GONIO_POINTS; ++i) {
        const auto& g = gonio_[(gonioPos_ + i) % MR_GONIO_POINTS];
        f.gonio[i][0] = g[0];
        f.gonio[i][1] = g[1];
    }
    f.node_count = 0;
    pk_[0] = pk_[1] = tpk_[0] = tpk_[1] = 0;

    // seqlock write
    const uint32_t s = seq_.load(std::memory_order_relaxed);
    seq_.store(s + 1, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    std::memcpy(&shared_, &f, sizeof f);
    std::atomic_thread_fence(std::memory_order_release);
    seq_.store(s + 2, std::memory_order_release);
}

bool Meter::latest(mr_frame_t& out) const {
    for (int tries = 0; tries < 100; ++tries) {
        const uint32_t s1 = seq_.load(std::memory_order_acquire);
        if (s1 == 0) return false;
        if (s1 & 1u) continue;
        std::memcpy(&out, &shared_, sizeof out);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (seq_.load(std::memory_order_relaxed) == s1) return true;
    }
    return false;
}

}  // namespace mr
