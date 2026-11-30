/*
 * MR-1 screen renderer and UI state. Plain C99, no allocation, no OS calls:
 * the same file builds into the plugin's simulator and the ESP32-P4 firmware.
 *
 * Use:
 *   mr_ui_t ui;  mr_ui_init(&ui);
 *   every frame:  act = mr_ui_tick(&ui, frame_or_NULL, dt_seconds);
 *                 mr_render(&ui, rgb);              // MR_W * MR_H * 3 bytes, RGB888
 *   input:        act = mr_ui_event(&ui, MR_EV_KEY_DOWN, MR_KEY_HOLD); ...
 *   leds:         mr_ui_leds(&ui, on);              // one byte per key, 0 or 1
 * An action (MR_ACT_RESET_INTEGRATED) must be passed back to the measuring side.
 */
#ifndef MR_RENDER_H
#define MR_RENDER_H

#include <stdint.h>
#include "mr/frame.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MR_W 1280
#define MR_H 400
#define MR_HIST 310

enum { MR_MODE_LOUD, MR_MODE_RTA, MR_MODE_PHASE, MR_MODE_PPM, MR_MODE_VU, MR_MODE_NODES, MR_MODE_COUNT };
enum { MR_KEY_A, MR_KEY_B, MR_KEY_WIDE, MR_KEY_HOLD, MR_KEY_RESET, MR_KEY_COUNT };
enum { MR_EV_KEY_DOWN, MR_EV_KEY_UP, MR_EV_TURN, MR_EV_PUSH };
enum { MR_ACT_NONE = 0, MR_ACT_RESET_INTEGRATED = 1 };
enum { MR_TARGET_COUNT = 4 };

typedef struct {
    /* persistent settings (save these) */
    uint8_t mode[2];      /* window A, window B */
    uint8_t sel;          /* 0 = A, 1 = B */
    uint8_t wide;
    uint8_t target;       /* index into the delivery targets */

    /* live state */
    uint8_t hold;
    uint8_t have_frame;
    float   stale_s;      /* seconds since the last new frame */
    float   reset_held_s; /* < 0 when RESET is up */
    uint8_t reset_fired;
    float   reset_flash_s;
    float   clock_s;
    mr_frame_t f;

    float hist[MR_HIST];
    int   hist_pos, hist_fill;
    float hist_t;
    float rta[MR_RTA_BANDS];
    float pk_hold[2], pk_hold_t[2];
    float gonio_gain;
} mr_ui_t;

void        mr_ui_init(mr_ui_t* ui);
int         mr_ui_event(mr_ui_t* ui, int ev, int arg);
int         mr_ui_tick(mr_ui_t* ui, const mr_frame_t* fresh, float dt);
void        mr_ui_leds(const mr_ui_t* ui, uint8_t on[MR_KEY_COUNT]);
void        mr_render(const mr_ui_t* ui, uint8_t* rgb);

const char* mr_mode_name(int mode);
const char* mr_target_name(int target);
float       mr_target_lufs(int target);

/* dot-matrix font, 5 x 7, ASCII 32..95 (lower case maps to upper) */
extern const uint8_t mr_font5x7[64][7];

#ifdef __cplusplus
}
#endif

#endif
