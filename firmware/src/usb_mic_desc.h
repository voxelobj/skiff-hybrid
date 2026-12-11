/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once

typedef struct {
    uint8_t cfg, iface, alt, ep, channels, sampling_ctl;
    uint16_t max_packet;
    uint8_t rate48;
} usb_mic_desc_t;

static uint32_t usb_mic_frequency(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
}

/* UAC1 PCM Type I, full speed, 16-bit, interval 1. Prefer 44.1 kHz across
 * alternate settings. An endpoint with several rates needs SET_CUR. */
static int usb_mic_parse(const uint8_t *d, uint32_t len, usb_mic_desc_t *out)
{
    usb_mic_desc_t candidate = {0}, best = {0};
    uint32_t as = 0, pcm = 0, rates = 0, variable = 0, have_ctl = 0;
    if (len < 9u || d[0] != 9u || d[1] != 2u || !d[5] ||
        ((uint32_t)d[2] | (uint32_t)d[3] << 8) != len)
        return 0;
    for (uint32_t pos = 9; pos <= len;) {
        const uint8_t *p = d + pos;
        uint32_t n = pos == len ? 0u : p[0];
        if (pos < len && (n < 2u || n > len - pos))
            return 0;
        if (!n || p[1] == 4u) {
            if (pcm && candidate.ep && (!variable || have_ctl)) {
                uint32_t stride = 2u * candidate.channels;
                if ((rates & 1u) && candidate.max_packet >= 45u * stride)
                    candidate.rate48 = 0;
                else if ((rates & 2u) && candidate.max_packet >= 48u * stride)
                    candidate.rate48 = 1;
                else
                    candidate.ep = 0;
                candidate.sampling_ctl = variable != 0u;
                if (candidate.ep && (!best.ep || (best.rate48 && !candidate.rate48)))
                    best = candidate;
            }
            if (!n)
                break;
            candidate = (usb_mic_desc_t){0};
            pcm = rates = variable = have_ctl = 0;
            as = n >= 9u && p[3] && p[4] && p[5] == 1u && p[6] == 2u && p[7] == 0u;
            if (as) {
                candidate.cfg = d[5];
                candidate.iface = p[2];
                candidate.alt = p[3];
            }
        } else if (as && p[1] == 0x24u && n >= 7u && p[2] == 1u) {
            pcm = p[5] == 1u && p[6] == 0u;
        } else if (as && p[1] == 0x24u && n >= 8u && p[2] == 2u) {
            candidate.channels = p[4];
            rates = 0;
            if (p[3] == 1u && (p[4] == 1u || p[4] == 2u) && p[5] == 2u && p[6] == 16u) {
                variable = p[7] != 1u;
                if (!p[7] && n >= 14u) {
                    uint32_t first = usb_mic_frequency(p + 8), last = usb_mic_frequency(p + 11);
                    rates = (first <= 44100u && last >= 44100u) | (uint32_t)(first <= 48000u && last >= 48000u) << 1;
                } else if (n >= 8u + 3u * p[7]) {
                    for (uint32_t i = 0; i < p[7]; i++) {
                        uint32_t rate = usb_mic_frequency(p + 8 + 3u * i);
                        rates |= (rate == 44100u) | (uint32_t)(rate == 48000u) << 1;
                    }
                }
            }
        } else if (as && p[1] == 5u && n >= 7u) {
            uint32_t max = (uint32_t)p[4] | (uint32_t)p[5] << 8;
            if ((p[2] & 0xf0u) == 0x80u && (p[2] & 15u) && (p[3] & 0x33u) == 1u &&
                p[6] == 1u && max <= 196u) {
                candidate.ep = p[2];
                candidate.max_packet = (uint16_t)max;
            }
        } else if (as && candidate.ep && p[1] == 0x25u && n >= 4u && p[2] == 1u) {
            have_ctl = p[3] & 1u;
        }
        pos += n;
    }
    *out = best;
    return best.ep != 0u;
}
