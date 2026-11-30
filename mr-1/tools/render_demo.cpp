// Renders the MR-1 screens from a generated test mix through the real meter and renderer.
//   mr_render_demo <out_dir>    -> writes <out_dir>/<name>.ppm for each screen layout
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "mr/demo_mix.hpp"
#include "mr/dsp.hpp"
#include "mr/render.h"

static bool writePpm(const std::string& path, const std::vector<uint8_t>& rgb) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", MR_W, MR_H);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return true;
}

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    const double fs = 48000;
    mr::Meter meter;
    meter.prepare(fs, 2);
    mr::DemoMix mix(fs);
    mr_ui_t ui;
    mr_ui_init(&ui);
    std::vector<uint8_t> rgb(MR_W * MR_H * 3);

    const int perFrame = 800;   // 1/60 s
    std::vector<float> l(perFrame), r(perFrame);
    auto run = [&](double seconds) {
        const int frames = static_cast<int>(seconds * 60);
        for (int k = 0; k < frames; ++k) {
            for (int i = 0; i < perFrame; ++i) mix.next(l[i], r[i]);
            const float* ch[2] = {l.data(), r.data()};
            meter.process(ch, 2, perFrame);
            mr_frame_t f;
            const bool have = meter.latest(f);
            if (mr_ui_tick(&ui, have ? &f : nullptr, 1.0f / 60.0f) == MR_ACT_RESET_INTEGRATED) meter.requestReset();
        }
    };
    auto shot = [&](const char* name) {
        mr_render(&ui, rgb.data());
        const std::string p = out + "/" + name + ".ppm";
        std::printf("%s %s\n", writePpm(p, rgb) ? "wrote" : "FAILED", p.c_str());
    };

    shot("00_no_signal");
    run(30);
    ui.mode[0] = MR_MODE_LOUD;  ui.mode[1] = MR_MODE_RTA;   shot("01_loud_rta");
    ui.mode[0] = MR_MODE_PHASE; ui.mode[1] = MR_MODE_PPM;   run(0.5); shot("02_phase_peak");
    ui.mode[0] = MR_MODE_VU;    ui.mode[1] = MR_MODE_NODES; run(0.5); shot("03_vu_nodes");
    ui.wide = 1; ui.sel = 0; ui.mode[0] = MR_MODE_LOUD;     run(0.5); shot("04_wide_loud");
    ui.mode[0] = MR_MODE_PHASE;                             run(0.5); shot("05_wide_phase");
    ui.mode[0] = MR_MODE_RTA;                               run(0.5); shot("06_wide_rta");
    ui.wide = 0; ui.mode[0] = MR_MODE_LOUD; ui.mode[1] = MR_MODE_RTA;
    mr_ui_event(&ui, MR_EV_KEY_DOWN, MR_KEY_HOLD);          run(0.5); shot("07_hold");
    return 0;
}
