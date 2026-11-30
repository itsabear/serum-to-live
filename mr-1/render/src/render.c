/* MR-1 screens. See mr/render.h. Pure C99: runs in the plugin simulator and on the ESP32-P4. */
#include "mr/render.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* ------------------------------------------------------------------ palette */
typedef struct { uint8_t r, g, b; } rgb_t;
static const rgb_t C_BG = {0, 0, 0};
static const rgb_t C_WHITE = {0xF4, 0xF4, 0xF0};
static const rgb_t C_GREY = {0x8A, 0x8A, 0x85};
static const rgb_t C_DIM = {0x3A, 0x3A, 0x37};
static const rgb_t C_HIST = {0x6A, 0x6A, 0x66};
static const rgb_t C_ORANGE = {0xFF, 0x44, 0x00};
static const rgb_t C_DIV = {0x16, 0x16, 0x15};

/* ------------------------------------------------------------------ settings */
static const char* const k_modes[MR_MODE_COUNT] = {"LOUD", "RTA", "PHASE", "PEAK", "VU", "NODES"};
static const char* const k_targets[MR_TARGET_COUNT] = {"STREAMING", "APPLE", "CLUB", "BROADCAST"};
static const float k_target_lufs[MR_TARGET_COUNT] = {-14.0f, -16.0f, -8.0f, -23.0f};

const char* mr_mode_name(int m) { return (m >= 0 && m < MR_MODE_COUNT) ? k_modes[m] : "?"; }
const char* mr_target_name(int t) { return (t >= 0 && t < MR_TARGET_COUNT) ? k_targets[t] : "?"; }
float mr_target_lufs(int t) { return (t >= 0 && t < MR_TARGET_COUNT) ? k_target_lufs[t] : -14.0f; }

/* ------------------------------------------------------------------ UI state */
void mr_ui_init(mr_ui_t* ui) {
    memset(ui, 0, sizeof *ui);
    ui->mode[0] = MR_MODE_LOUD;
    ui->mode[1] = MR_MODE_RTA;
    ui->reset_held_s = -1.0f;
    ui->stale_s = 99.0f;
    ui->gonio_gain = 1.0f;
    for (int i = 0; i < MR_RTA_BANDS; ++i) ui->rta[i] = -120.0f;
    ui->pk_hold[0] = ui->pk_hold[1] = MR_DB_NONE;
}

int mr_ui_event(mr_ui_t* ui, int ev, int arg) {
    switch (ev) {
    case MR_EV_KEY_DOWN:
        switch (arg) {
        case MR_KEY_A: ui->sel = 0; break;
        case MR_KEY_B: ui->sel = 1; break;
        case MR_KEY_WIDE: ui->wide = !ui->wide; break;
        case MR_KEY_HOLD: ui->hold = !ui->hold; break;
        case MR_KEY_RESET: ui->reset_held_s = 0.0f; ui->reset_fired = 0; break;
        }
        break;
    case MR_EV_KEY_UP:
        if (arg == MR_KEY_RESET) ui->reset_held_s = -1.0f;
        break;
    case MR_EV_TURN: {
        int m = ui->mode[ui->sel] + (arg < 0 ? -1 : 1);
        ui->mode[ui->sel] = (uint8_t)((m + MR_MODE_COUNT) % MR_MODE_COUNT);
        break;
    }
    case MR_EV_PUSH:
        ui->target = (uint8_t)((ui->target + 1) % MR_TARGET_COUNT);
        break;
    }
    return MR_ACT_NONE;
}

static void hist_clear(mr_ui_t* ui) { ui->hist_pos = ui->hist_fill = 0; }

int mr_ui_tick(mr_ui_t* ui, const mr_frame_t* fresh, float dt) {
    int act = MR_ACT_NONE;
    ui->clock_s += dt;
    if (ui->reset_flash_s > 0) ui->reset_flash_s -= dt;

    if (ui->reset_held_s >= 0.0f) {
        ui->reset_held_s += dt;
        if (ui->reset_held_s >= 0.5f && !ui->reset_fired) {
            ui->reset_fired = 1;
            ui->reset_flash_s = 0.35f;
            ui->pk_hold[0] = ui->pk_hold[1] = MR_DB_NONE;
            hist_clear(ui);
            act = MR_ACT_RESET_INTEGRATED;
        }
    }

    if (!fresh) {
        ui->stale_s += dt;
        return act;
    }
    ui->stale_s = 0;
    if (ui->hold) return act;   /* frozen: keep showing the last frame */

    ui->f = *fresh;
    ui->have_frame = 1;

    /* short-term history, one bar every 0.2 s */
    ui->hist_t += dt;
    if (ui->hist_t >= 0.2f) {
        ui->hist_t = 0;
        ui->hist[ui->hist_pos] = fresh->lufs_s;
        ui->hist_pos = (ui->hist_pos + 1) % MR_HIST;
        if (ui->hist_fill < MR_HIST) ui->hist_fill++;
    }
    /* RTA display ballistics: instant rise, 24 dB/s fall */
    for (int b = 0; b < MR_RTA_BANDS; ++b) {
        float v = fresh->rta[b];
        if (v > ui->rta[b]) ui->rta[b] = v;
        else ui->rta[b] = fmaxf(v, ui->rta[b] - 24.0f * dt);
    }
    /* peak hold: 2 s, then 20 dB/s */
    const float pk[2] = {fresh->peak_l, fresh->peak_r};
    for (int c = 0; c < 2; ++c) {
        if (pk[c] >= ui->pk_hold[c]) { ui->pk_hold[c] = pk[c]; ui->pk_hold_t[c] = 0; }
        else if ((ui->pk_hold_t[c] += dt) > 2.0f) ui->pk_hold[c] -= 20.0f * dt;
    }
    /* goniometer auto gain */
    int mx = 1;
    for (int i = 0; i < fresh->gonio_count && i < MR_GONIO_POINTS; ++i) {
        int a = fresh->gonio[i][0] < 0 ? -fresh->gonio[i][0] : fresh->gonio[i][0];
        int b = fresh->gonio[i][1] < 0 ? -fresh->gonio[i][1] : fresh->gonio[i][1];
        if (a > mx) mx = a;
        if (b > mx) mx = b;
    }
    float want = 0.85f * 127.0f / (float)mx;
    if (want > 8.0f) want = 8.0f;
    ui->gonio_gain += (want - ui->gonio_gain) * (want < ui->gonio_gain ? 0.5f : 0.05f);
    return act;
}

void mr_ui_leds(const mr_ui_t* ui, uint8_t on[MR_KEY_COUNT]) {
    on[MR_KEY_A] = ui->sel == 0;
    on[MR_KEY_B] = ui->sel == 1;
    on[MR_KEY_WIDE] = ui->wide != 0;
    on[MR_KEY_HOLD] = ui->hold ? (fmodf(ui->clock_s, 1.2f) < 0.6f) : 0;
    on[MR_KEY_RESET] = (ui->reset_held_s >= 0.0f && !ui->reset_fired) || ui->reset_flash_s > 0;
}

/* ------------------------------------------------------------------ drawing primitives */
static uint8_t* fb;

static void fill(int x, int y, int w, int h, rgb_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > MR_W) w = MR_W - x;
    if (y + h > MR_H) h = MR_H - y;
    if (w <= 0 || h <= 0) return;
    for (int j = y; j < y + h; ++j) {
        uint8_t* p = fb + ((size_t)j * MR_W + x) * 3;
        for (int i = 0; i < w; ++i) { *p++ = c.r; *p++ = c.g; *p++ = c.b; }
    }
}

static void line(int x0, int y0, int x1, int y1, int t, rgb_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        fill(x0 - t / 2, y0 - t / 2, t, t, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

/* one font dot: a small square up to pitch 5, a round dot above (the TE dot-matrix look) */
static void dot(int x, int y, int p, rgb_t c) {
    if (p <= 5) {
        int d = p <= 2 ? p : p - 1;
        fill(x, y, d, d, c);
        return;
    }
    float r = p * 0.36f, cx = x + p * 0.4f, cy = y + p * 0.4f;
    int x0 = (int)(cx - r), x1 = (int)(cx + r + 1), y0 = (int)(cy - r), y1 = (int)(cy + r + 1);
    for (int j = y0; j <= y1; ++j)
        for (int i = x0; i <= x1; ++i) {
            float dx = i + 0.5f - cx, dy = j + 0.5f - cy;
            if (dx * dx + dy * dy <= r * r) fill(i, j, 1, 1, c);
        }
}

enum { AL_LEFT, AL_RIGHT, AL_CENTER };

static int text_width(const char* s, int p) {
    int n = (int)strlen(s);
    return n ? n * 6 * p - p : 0;
}

/* dot-matrix text: every font dot is a square of (pitch - gap) pixels */
static void text(int x, int y, const char* s, int p, rgb_t c, int align) {
    int w = text_width(s, p);
    if (align == AL_RIGHT) x -= w;
    else if (align == AL_CENTER) x -= w / 2;
    for (; *s; ++s, x += 6 * p) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 95) ch = '?';
        const uint8_t* g = mr_font5x7[ch - 32];
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col)
                if (g[row] & (0x10 >> col)) dot(x + col * p, y + row * p, p, c);
    }
}

static void fmt_db(char* out, int n, float v, int dec) {
    if (v <= -69.95f) { snprintf(out, (size_t)n, "-.-"); return; }
    snprintf(out, (size_t)n, dec == 0 ? "%+.0f" : (dec == 2 ? "%+.2f" : "%+.1f"), (double)v);
}

static void seg_h(int x, int y, int w, int h, float val, float lo, float hi, float warn, int n) {
    float sw = (float)w / (float)n;
    for (int i = 0; i < n; ++i) {
        float v = lo + (hi - lo) * ((float)i + 0.5f) / (float)n;
        rgb_t c = v <= val ? (v > warn ? C_ORANGE : C_WHITE) : C_DIM;
        fill(x + (int)(i * sw), y, (int)sw - 3, h, c);
    }
}

static void seg_v(int x, int y, int w, int h, float val, float lo, float hi, float warn, int n) {
    float sh = (float)h / (float)n;
    for (int i = 0; i < n; ++i) {
        float v = lo + (hi - lo) * ((float)i + 0.5f) / (float)n;
        rgb_t c = v <= val ? (v > warn ? C_ORANGE : C_WHITE) : C_DIM;
        fill(x, y + h - (int)((i + 1) * sh), w, (int)sh - 3, c);
    }
}

static void head(int x, int w, const char* l, const char* r) {
    text(x + 14, 16, l, 3, C_GREY, AL_LEFT);
    text(x + w - 14, 16, r, 3, C_GREY, AL_RIGHT);
}

/* ------------------------------------------------------------------ screens */
static void scr_loud(const mr_ui_t* ui, int x, int w) {
    const mr_frame_t* f = &ui->f;
    const float tgt = mr_target_lufs(ui->target);
    char buf[48], v[16];
    fmt_db(v, sizeof v, tgt, 0);
    snprintf(buf, sizeof buf, "LOUDNESS * %s %s", mr_target_name(ui->target), v);
    head(x, w, buf, "LUFS");

    int big = w > 800 ? 19 : 14;
    fmt_db(v, sizeof v, f->lufs_s, 1);
    text(x + 16, 58 + 7 * big - 28, "S", 4, C_GREY, AL_LEFT);
    text(x + 60, 58, v, big, f->lufs_s > tgt ? C_ORANGE : C_WHITE, AL_LEFT);

    struct { const char* l; float v; int dec; int hot; } col[4] = {
        {"M", f->lufs_m, 1, f->lufs_m > tgt},
        {"I", f->lufs_i, 1, f->lufs_i > tgt},
        {"LRA", f->lra, 1, 0},
        {"TP", f->tp_max, 1, f->tp_max > -1.0f},
    };
    int cw = (w - 28) / 4;
    for (int i = 0; i < 4; ++i) {
        text(x + 14 + i * cw, 204, col[i].l, 3, C_GREY, AL_LEFT);
        if (i == 2) snprintf(v, sizeof v, "%.1f", (double)col[i].v);
        else fmt_db(v, sizeof v, col[i].v, col[i].dec);
        text(x + 14 + i * cw, 228, v, w > 800 ? 6 : 4, col[i].hot ? C_ORANGE : C_WHITE, AL_LEFT);
    }

    /* short-term history with the target line */
    int hx = x + 14, hy = 296, hw = w - 28, hh = 86;
    int bars = w > 800 ? MR_HIST : MR_HIST / 2;
    float bw = (float)hw / (float)bars;
    int n = ui->hist_fill < bars ? ui->hist_fill : bars;
    const float lo = -30.0f, hi = -4.0f;
    for (int k = 0; k < n; ++k) {
        int idx = (ui->hist_pos - n + k + MR_HIST) % MR_HIST;
        float val = ui->hist[idx];
        if (val < lo) continue;
        int bh = (int)((val - lo) / (hi - lo) * hh);
        if (bh > hh) bh = hh;
        if (bh < 2) bh = 2;
        int bx = hx + (int)((float)(bars - n + k) * bw);
        fill(bx, hy + hh - bh, (int)bw > 1 ? (int)bw - 1 : 1, bh, val > tgt ? C_ORANGE : C_HIST);
    }
    int ty = hy + hh - (int)((tgt - lo) / (hi - lo) * hh);
    for (int k = 0; k < hw; k += 10) fill(hx + k, ty, 5, 2, C_ORANGE);
}

static void scr_rta(const mr_ui_t* ui, int x, int w) {
    head(x, w, "RTA * 1/3 OCT * 3 DB", "20-20K");
    int n = MR_RTA_BANDS, bx = x + 14;
    float bw = (float)(w - 28) / (float)n;
    for (int b = 0; b < n; ++b) {
        float level = ui->rta[b] + 3.0f * log2f(mr_rta_centres[b] / 1000.0f);   /* 3 dB/oct slope */
        seg_v(bx + (int)(b * bw), 62, (int)bw - 4, 288, level, -60.0f, 0.0f, -6.0f, 26);
    }
    static const int lb[5] = {2, 8, 14, 20, 26};
    static const char* const ln[5] = {"31", "125", "500", "2K", "8K"};
    for (int i = 0; i < 5; ++i)
        text(bx + (int)(lb[i] * bw + bw / 2), 368, ln[i], 3, C_GREY, AL_CENTER);
}

static void scr_phase(const mr_ui_t* ui, int x, int w) {
    const mr_frame_t* f = &ui->f;
    head(x, w, "PHASE * M/S", "CORR");
    int cx = x + (w > 800 ? w / 3 : w / 2), cy = 205, r = 135;
    fill(cx - r, cy - 1, 2 * r, 2, C_DIM);
    fill(cx - 1, cy - r, 2, 2 * r, C_DIM);
    float g = ui->gonio_gain;
    for (int i = 0; i < f->gonio_count && i < MR_GONIO_POINTS; ++i) {
        float sx = f->gonio[i][0] / 127.0f * g, my = f->gonio[i][1] / 127.0f * g;
        if (sx > 1) sx = 1;
        if (sx < -1) sx = -1;
        if (my > 1) my = 1;
        if (my < -1) my = -1;
        fill(cx + (int)(sx * r), cy - (int)(my * r), 2, 2, C_WHITE);
    }
    int bxx = w > 800 ? x + (int)(w * 0.62f) : x + 20;
    int bw = w > 800 ? (int)(w * 0.34f) : w - 40;
    int by = w > 800 ? 190 : 358;
    for (int i = 0; i < 40; ++i) {
        float v = -1.0f + 2.0f * ((float)i + 0.5f) / 40.0f;
        int on = f->corr >= 0 ? (v >= 0 && v <= f->corr) : (v < 0 && v >= f->corr);
        fill(bxx + i * bw / 40, by, bw / 40 - 3, 16, on ? (v < 0 ? C_ORANGE : C_WHITE) : C_DIM);
    }
    text(bxx, by - 26, "-1", 3, C_GREY, AL_LEFT);
    text(bxx + bw / 2, by - 26, "0", 3, C_GREY, AL_CENTER);
    text(bxx + bw, by - 26, "+1", 3, C_GREY, AL_RIGHT);
    if (w > 800) {
        char v[16];
        snprintf(v, sizeof v, "%+.2f", (double)f->corr);
        text(bxx, by + 50, v, 9, f->corr < 0 ? C_ORANGE : C_WHITE, AL_LEFT);
    }
}

static void scr_ppm(const mr_ui_t* ui, int x, int w) {
    const mr_frame_t* f = &ui->f;
    head(x, w, "PEAK * DBFS * QPPM", "HOLD 2S");
    const float lvl[2] = {f->ppm_l, f->ppm_r};
    static const char* const nm[2] = {"L", "R"};
    for (int c = 0; c < 2; ++c) {
        int y = 96 + c * 110;
        char v[16];
        text(x + 14, y + 12, nm[c], 4, C_GREY, AL_LEFT);
        seg_h(x + 50, y, w - 190, 44, lvl[c], -48.0f, 0.0f, -3.0f, w > 800 ? 80 : 44);
        fmt_db(v, sizeof v, ui->pk_hold[c], 1);
        text(x + w - 14, y + 8, v, 4, ui->pk_hold[c] > -1.0f ? C_ORANGE : C_WHITE, AL_RIGHT);
    }
    static const float ticks[5] = {-48, -24, -12, -6, 0};
    static const char* const tl[5] = {"-48", "-24", "-12", "-6", "0"};
    for (int i = 0; i < 5; ++i)
        text(x + 50 + (int)((ticks[i] + 48.0f) / 48.0f * (w - 190)), 336, tl[i], 3, C_GREY, AL_CENTER);
}

static void scr_vu(const mr_ui_t* ui, int x, int w) {
    const mr_frame_t* f = &ui->f;
    head(x, w, "VU * 0 = -18 DBFS", "300 MS");
    const float vu[2] = {f->vu_l + 18.0f, f->vu_r + 18.0f};
    static const char* const nm[2] = {"L", "R"};
    int cw = w / 2;
    for (int c = 0; c < 2; ++c) {
        int cx = x + cw * c + cw / 2, cy = 330;
        int r = (int)(cw * 0.42f);
        if (r > 220) r = 220;
        for (int k = 0; k <= 24; ++k) {
            float a = 3.14159265f * (1.2f + 0.6f * (float)k / 24.0f);
            int len = k % 6 == 0 ? 22 : 12;
            line(cx + (int)(cosf(a) * r), cy + (int)(sinf(a) * r),
                 cx + (int)(cosf(a) * (r - len)), cy + (int)(sinf(a) * (r - len)),
                 k % 6 == 0 ? 4 : 3, k > 20 ? C_ORANGE : C_DIM);
        }
        float t = (vu[c] + 20.0f) / 23.0f;   /* -20 .. +3 VU */
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        float a = 3.14159265f * (1.2f + 0.6f * t);
        line(cx, cy, cx + (int)(cosf(a) * (r - 6)), cy + (int)(sinf(a) * (r - 6)), 4, vu[c] > 0 ? C_ORANGE : C_WHITE);
        char v[16], s[24];
        fmt_db(v, sizeof v, vu[c] < -60 ? MR_DB_NONE : vu[c], 1);
        snprintf(s, sizeof s, "%s %s", nm[c], v);
        text(cx, cy + 32, s, 3, C_GREY, AL_CENTER);
    }
}

static void scr_nodes(const mr_ui_t* ui, int x, int w) {
    const mr_frame_t* f = &ui->f;
    char buf[32];
    snprintf(buf, sizeof buf, "NODES * %d / %d", f->node_count, MR_MAX_NODES);
    head(x, w, buf, "S * PEAK");
    if (f->node_count == 0) {
        text(x + w / 2, 170, "NO NODES YET", 5, C_WHITE, AL_CENTER);
        text(x + w / 2, 230, "PUT MR NODE ON A TRACK", 3, C_GREY, AL_CENTER);
        return;
    }
    int rows = f->node_count > 8 ? 8 : f->node_count;
    for (int i = 0; i < rows; ++i) {
        const mr_node_t* nd = &f->nodes[i];
        int y = 60 + i * 40;
        char name[MR_NODE_NAME_LEN + 1], v[16];
        memcpy(name, nd->name, MR_NODE_NAME_LEN);
        name[MR_NODE_NAME_LEN] = 0;
        text(x + 14, y + 6, name, 3, C_GREY, AL_LEFT);
        seg_h(x + 150, y + 6, w - 280, 20, nd->lufs_s, -40.0f, 0.0f, mr_target_lufs(ui->target), w > 800 ? 70 : 32);
        fmt_db(v, sizeof v, nd->lufs_s, 1);
        text(x + w - 14, y + 6, v, 3, nd->lufs_s > mr_target_lufs(ui->target) ? C_ORANGE : C_WHITE, AL_RIGHT);
    }
}

typedef void (*screen_fn)(const mr_ui_t*, int, int);
static const screen_fn k_screens[MR_MODE_COUNT] = {scr_loud, scr_rta, scr_phase, scr_ppm, scr_vu, scr_nodes};

void mr_render(const mr_ui_t* ui, uint8_t* rgb) {
    fb = rgb;
    fill(0, 0, MR_W, MR_H, C_BG);

    if (!ui->have_frame || ui->stale_s > 0.2f) {
        text(MR_W / 2, 150, "NO SIGNAL", 9, C_GREY, AL_CENTER);
        text(MR_W / 2, 240, "PUT MR MASTER ON THE MASTER TRACK", 3, C_DIM, AL_CENTER);
    } else if (ui->wide) {
        k_screens[ui->mode[ui->sel] % MR_MODE_COUNT](ui, 0, MR_W);
    } else {
        k_screens[ui->mode[0] % MR_MODE_COUNT](ui, 0, 620);
        k_screens[ui->mode[1] % MR_MODE_COUNT](ui, 660, 620);
        fill(637, 20, 6, MR_H - 40, C_DIV);
        fill(ui->sel == 0 ? 14 : 674, 0, 40, 4, C_ORANGE);
    }
    if (ui->hold) {
        fill(MR_W - 130, MR_H - 36, 116, 26, C_ORANGE);
        text(MR_W - 72, MR_H - 30, "HOLD", 2, C_BG, AL_CENTER);
    }
    /* dot-matrix screen texture: darken every 4th row and column */
    for (int y = 0; y < MR_H; ++y) {
        uint8_t* p = rgb + (size_t)y * MR_W * 3;
        int rowLine = (y & 3) == 0;
        for (int x = 0; x < MR_W; ++x, p += 3)
            if (rowLine || (x & 3) == 0) { p[0] = (uint8_t)(p[0] * 0.62f); p[1] = (uint8_t)(p[1] * 0.62f); p[2] = (uint8_t)(p[2] * 0.62f); }
    }
}
