/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

/* The sampler and monitor consume 44.1 kHz stereo frames. A 48 kHz stream
 * advances by 160/147 source frames per output frame, across USB packets. */
typedef struct {
    uint16_t phase;
    int16_t previous[2];
} usb_mic_pcm_t;

static uint32_t usb_mic_pcm(usb_mic_pcm_t *s, int16_t *out, const int16_t *in,
                            uint32_t frames, uint32_t channels, uint32_t rate48)
{
    uint32_t written = 0, phase = s->phase;
    for (uint32_t i = 0; i < frames; i++, in += channels) {
        int32_t left = in[0], right = in[channels - 1u];
        if (!rate48) {
            out[2u * written] = (int16_t)left;
            out[2u * written + 1u] = (int16_t)right;
            written++;
            continue;
        }
        if (phase < 147u) {
            out[2u * written] = (int16_t)(s->previous[0] + (left - s->previous[0]) * (int32_t)phase / 147);
            out[2u * written + 1u] = (int16_t)(s->previous[1] + (right - s->previous[1]) * (int32_t)phase / 147);
            written++;
            phase += 160u;
        }
        phase -= 147u;
        s->previous[0] = (int16_t)left;
        s->previous[1] = (int16_t)right;
    }
    s->phase = (uint16_t)phase;
    return written;
}
