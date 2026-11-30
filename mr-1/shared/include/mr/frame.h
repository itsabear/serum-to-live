/*
 * MR-1 meter frame: everything the box needs to draw one picture.
 *
 * The plugin measures, fills one of these about 60 times a second and sends it
 * (later over USB, today straight into the simulator). The device never sees
 * audio, only these values. Plain C so the ESP32-P4 firmware can use it as is.
 */
#ifndef MR_FRAME_H
#define MR_FRAME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MR_FRAME_VERSION   1
#define MR_RTA_BANDS       31   /* ISO 1/3 octave, 20 Hz .. 20 kHz */
#define MR_GONIO_POINTS    512
#define MR_MAX_NODES       16
#define MR_NODE_NAME_LEN   12

/* "no reading yet" for any dB value */
#define MR_DB_NONE (-200.0f)

typedef struct {
    char  name[MR_NODE_NAME_LEN]; /* upper case, not necessarily 0-terminated at full length */
    float lufs_s;                 /* short-term loudness, LUFS */
    float peak;                   /* sample peak since last frame, dBFS */
} mr_node_t;

typedef struct {
    uint16_t version;          /* MR_FRAME_VERSION */
    uint16_t flags;            /* reserved */
    uint32_t seq;              /* increments every frame */
    float    sample_rate;

    /* loudness, ITU-R BS.1770 / EBU R128 */
    float lufs_m;              /* momentary, 400 ms */
    float lufs_s;              /* short-term, 3 s */
    float lufs_i;              /* integrated since reset (gated) */
    float lra;                 /* loudness range, LU (EBU Tech 3342) */

    /* peaks, highest value since the previous frame */
    float tp_l, tp_r;          /* true peak, dBTP (4x oversampled) */
    float tp_max;              /* highest true peak since reset, dBTP */
    float peak_l, peak_r;      /* sample peak, dBFS */
    float rms_l, rms_r;        /* RMS, 300 ms, dBFS (sine = peak - 3 dB) */
    float vu_l, vu_r;          /* VU ballistics, dBFS RMS-equivalent */
    float ppm_l, ppm_r;        /* quasi-peak (10 ms integration), dBFS */

    float corr;                /* phase correlation, -1 .. +1 */

    float rta[MR_RTA_BANDS];   /* band level, dB re full-scale sine, no slope */

    uint16_t gonio_count;
    int8_t   gonio[MR_GONIO_POINTS][2];   /* [0] side (x), [1] mid (y), scaled to +-127 */

    uint8_t  node_count;
    mr_node_t nodes[MR_MAX_NODES];
} mr_frame_t;

/* the 31 band centre frequencies, Hz */
extern const float mr_rta_centres[MR_RTA_BANDS];

#ifdef __cplusplus
}
#endif

#endif
