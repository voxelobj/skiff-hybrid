/* SPDX-License-Identifier: GPL-3.0-only */
/* Host/Wasm: parse the native composite descriptor and drive the exact EP4 OUT
 * packet acceptance code. No SIE registers or physical device are accessed. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#define FELUCCA_SAMPLER 1
#define FELUCCA_UAC 1
#define FELUCCA_OTA 0
#ifndef T_CDC
#define T_CDC 0
#endif
#define FELUCCA_CDC T_CDC
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
static uint32_t input_on, faults, frames;
static int16_t received[98];
static void sample_record_usb(uint32_t on) { input_on = on; }
static void sample_record_bad_packet(void) { faults++; }
static void sample_record_pcm(const int16_t *p, uint32_t n) { frames += n; memcpy(received, p, n * 4u); }
static void fm1_delay_ms(uint32_t ms) { (void)ms; }
#include "../firmware/src/usb.c"
#include "../firmware/src/usb_mic_desc.h"
#include "../firmware/src/usb_mic_pcm.h"

/* Model EP0's DMA count and completion flags, with BOYALINK's device header. */
static const uint8_t boya_device[] = {
    0x12, 1, 0x10, 1, 0, 0, 0, 0x40, 0x4a, 0x4c, 0x56, 0x41, 0, 1, 1, 2, 3, 1
};
static const uint8_t boya_config[] = {
    0x09, 0x02, 0x8c, 0x00, 0x03, 0x01, 0x00, 0x80, 0x32,
    0x09, 0x04, 0x00, 0x00, 0x02, 0xff, 0xf0, 0x00, 0x07,
    0x07, 0x05, 0x81, 0x02, 0x40, 0x00, 0x01,
    0x07, 0x05, 0x01, 0x02, 0x40, 0x00, 0x01,
    0x09, 0x04, 0x01, 0x00, 0x00, 0x01, 0x01, 0x00, 0x06,
    0x09, 0x24, 0x01, 0x00, 0x01, 0x28, 0x00, 0x01, 0x02,
    0x0c, 0x24, 0x02, 0x04, 0x01, 0x02, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00,
    0x09, 0x24, 0x03, 0x06, 0x01, 0x01, 0x02, 0x07, 0x00,
    0x07, 0x24, 0x05, 0x07, 0x01, 0x05, 0x00,
    0x0a, 0x24, 0x06, 0x05, 0x04, 0x01, 0x43, 0x00, 0x00, 0x00,
    0x09, 0x04, 0x02, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00,
    0x09, 0x04, 0x02, 0x01, 0x01, 0x01, 0x02, 0x00, 0x00,
    0x07, 0x24, 0x01, 0x06, 0x01, 0x01, 0x00,
    0x0b, 0x24, 0x02, 0x01, 0x02, 0x02, 0x10, 0x01, 0x80, 0xbb, 0x00,
    0x09, 0x05, 0x83, 0x05, 0xc0, 0x00, 0x01, 0x00, 0x00,
    0x07, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00
};
static uint32_t ep0_dma_len, ep0_csr, ep0_read_count, ep0_requested, ep0_failure;
static uint32_t ep0_attempts, ep0_transient_nak, ep0_offset, ep0_kind;
static uint8_t ep0_target, ep0_address, ep0_next_address, ep0_header_fault;
static void fm1_wdt_feed(void) { fm1_ms++; }
static void uh_wait(uint32_t ms) { fm1_ms += ms; }

static void ep0_mock_dma(void *buf, uint32_t count)
{
    assert(buf == ep0buf);
    ep0_dma_len = count;
}

static uint32_t ep0_mock_read(uint32_t reg)
{
    assert(reg == S_CSR0 || reg == S_COUNT0);
    return reg == S_CSR0 ? ep0_csr : ep0_read_count;
}

static void ep0_mock_write(uint32_t reg, uint32_t value)
{
    if (reg == S_FADDR)
        ep0_target = (uint8_t)value;
    if (reg != S_CSR0)
        return;
    ep0_csr = 0;
    if (value == 0x0au) {
        assert(ep0_dma_len == 8 && (ep0buf[1] == 6 || ep0buf[1] == 5));
        ep0_next_address = ep0buf[1] == 5 ? ep0buf[2] : 0;
        if (ep0_header_fault)
            assert(ep0_target == ep0_address);
        ep0_requested = ep0buf[6] | (uint32_t)ep0buf[7] << 8;
        ep0_kind = ep0buf[3];
        ep0_offset = 0;
        if (ep0_failure == USB_MIC_EP0_SETUP)
            ep0_csr = 0x10u;
    } else if (value == 0x20u) {
        ep0_attempts++;
        if (ep0_failure == USB_MIC_EP0_DATA || ep0_transient_nak) {
            ep0_csr = 0x80u;
            ep0_transient_nak = 0;
            return;
        }
        const uint8_t *descriptor = ep0_kind == 1u ? boya_device : boya_config;
        uint32_t size = ep0_kind == 1u ? sizeof boya_device : sizeof boya_config;
        uint32_t total = ep0_requested < size ? ep0_requested : size;
        assert(ep0_offset <= total);
        uint32_t left = total - ep0_offset;
        ep0_read_count = left < 64u ? left : 64u;
        memcpy(ep0buf, descriptor + ep0_offset, ep0_read_count);
        if (ep0_header_fault && ep0_kind == 1u && !ep0_target && ep0_read_count >= 8u)
            ep0buf[7] = 0u;
        ep0_offset += ep0_read_count;
        if (ep0_failure == USB_MIC_EP0_DATA_LENGTH)
            ep0_read_count = 65;
        ep0_csr = 1u;
    } else if (value == 0x42u) {
        assert(ep0_dma_len == 0u);
        if (ep0_failure == USB_MIC_EP0_STATUS)
            ep0_csr = 4u;
    } else if (value == 0x60u) {
        assert(ep0_target == 0 && ep0_next_address);
        ep0_address = ep0_next_address;
        ep0_csr = 1u;
    } else {
        assert(value == 0u);
    }
}

static void ep0_mock_sync(void) {}
#define sie_wr ep0_mock_write
#define sie_rd ep0_mock_read
#define fm1_usb_ep0_send ep0_mock_dma
#define fm1_usb_rx_sync ep0_mock_sync
#include "../firmware/src/usb_mic_ep0.c"
#undef sie_wr
#undef sie_rd
#undef fm1_usb_ep0_send
#undef fm1_usb_rx_sync

static void check_mic_ep0(void)
{
    uint8_t descriptor[64];
    assert(uh_ctl(0, 0x80, 6, 0x100, 0, 8, descriptor, 8) == 8);
    assert(!memcmp(descriptor, boya_device, 8));
    assert(uh_ctl(0, 0x80, 6, 0x100, 0, 64, descriptor, 64) == sizeof boya_device);
    assert(!memcmp(descriptor, boya_device, sizeof boya_device));
    ep0_attempts = 0;
    ep0_transient_nak = 1;
    assert(uh_ctl(0, 0x80, 6, 0x100, 0, 18, descriptor, 64) == sizeof boya_device);
    assert(ep0_attempts == 2u && !memcmp(descriptor, boya_device, sizeof boya_device));
    for (ep0_failure = USB_MIC_EP0_SETUP; ep0_failure <= USB_MIC_EP0_STATUS; ep0_failure++)
        assert(uh_ctl(0, 0x80, 6, 0x100, 0, 64, descriptor, 64) == -(int)ep0_failure);
    ep0_failure = 0;
    ep0_attempts = 0;
    uint8_t config[sizeof boya_config];
    assert(uh_ctl(2, 0x80, 6, 0x200, 0, sizeof config, config, 64) == sizeof config);
    assert(ep0_attempts == 3u && !memcmp(config, boya_config, sizeof config));
    usb_mic_desc_t mic;
    assert(usb_mic_parse(config, sizeof config, &mic));
    assert(mic.ep == 0x83 && mic.iface == 2 && mic.rate48 && mic.channels == 2 && mic.max_packet == 192);
    int16_t detail;
    ep0_header_fault = 1;
    assert(uh_identify(2, 18, descriptor, &detail) == -USB_MIC_DEVICE_HEADER);
    assert(detail == sizeof boya_device && !ep0_address);
    assert(uh_identify(2, 0, descriptor, &detail) == 64);
    assert(ep0_address == 2 && !memcmp(descriptor, boya_device, sizeof boya_device));
    ep0_header_fault = ep0_address = 0;
}

static void check_microphone(void)
{
    uint8_t mic[] = {
        9, 2, 58, 0, 1, 3, 0, 0x80, 50,
        9, 4, 2, 0, 0, 1, 2, 0, 0,
        9, 4, 2, 1, 1, 1, 2, 0, 0,
        7, 0x24, 1, 3, 1, 1, 0,
        11, 0x24, 2, 1, 1, 2, 16, 1, 0x80, 0xbb, 0,
        9, 5, 0x83, 5, 98, 0, 1, 0, 0,
        4, 0x25, 1, 0
    };
    usb_mic_desc_t desc;
    assert(usb_mic_parse(mic, sizeof mic, &desc));
    assert(desc.cfg == 3 && desc.iface == 2 && desc.alt == 1 && desc.ep == 0x83 &&
           desc.max_packet == 98 && desc.channels == 1 && desc.rate48 && !desc.sampling_ctl);
    assert(!usb_mic_parse(mic, sizeof mic - 1, &desc));
    mic[47] = 3;                                    /* OUT is playback, not capture */
    assert(!usb_mic_parse(mic, sizeof mic, &desc));
    mic[47] = 0x83;
    mic[39] = 3;                                    /* three-byte sample container */
    assert(!usb_mic_parse(mic, sizeof mic, &desc));
    mic[39] = 2;
    mic[40] = 24;                                   /* UAC1 with 24-bit-only audio */
    assert(!usb_mic_parse(mic, sizeof mic, &desc));
    mic[40] = 16;
    mic[42] = 0x44; mic[43] = 0xac;
    assert(usb_mic_parse(mic, sizeof mic, &desc) && !desc.rate48);
    uint8_t dual[sizeof mic + 3];
    memcpy(dual, mic, 45);
    memcpy(dual + 48, mic + 45, sizeof mic - 45);
    dual[2] = sizeof dual;
    dual[34] = 14;
    dual[41] = 2;
    dual[45] = 0x80; dual[46] = 0xbb; dual[47] = 0;
    dual[60] = 1;                                   /* endpoint sampling-frequency control */
    assert(usb_mic_parse(dual, sizeof dual, &desc) && desc.sampling_ctl && !desc.rate48);
    dual[60] = 0;
    assert(!usb_mic_parse(dual, sizeof dual, &desc));

    usb_mic_pcm_t converter = {0};
    int16_t mono[49], stereo[98];
    for (uint32_t i = 0; i < 49u; i++)
        mono[i] = (i & 1u) ? 32767 : -32768;
    assert(usb_mic_pcm(&converter, stereo, mono, 45, 1, 0) == 45);
    for (uint32_t i = 0; i < 45u; i++)
        assert(stereo[2u * i] == mono[i] && stereo[2u * i + 1u] == mono[i]);
    uint32_t frames = 0;
    for (uint32_t packet = 0; packet < 1000u; packet++) {
        uint32_t count = usb_mic_pcm(&converter, stereo, mono, 47u + 2u * (packet & 1u), 1, 1);
        for (uint32_t i = 0; i < count; i++)
            assert(stereo[2u * i] == stereo[2u * i + 1u]);
        frames += count;
    }
    assert(frames == 44100u && !converter.phase);
}

static void check_audio_profile(uint32_t mode, int receive, int transmit)
{
    const uint8_t *d;
    uint16_t length;
    uint32_t seen = 0, ep_in = 0, ep_out = 0, midi = 0, serial = 0;
    uint32_t iface = 0, alt = 0, audio_if = 0;
    usb_audio_switch(mode, 0);
    assert(usb_audio_can_receive() == receive);
    assert(get_desc(0x0100, &d, &length) && length == 18 && d[13] == 4u + mode);
    assert(get_desc(0x0200, &d, &length) && (d[2] | (uint32_t)d[3] << 8) == length);
    assert(d[4] == 2u + receive + transmit + 2u * USB_CDC_ON);
    for (uint32_t off = 0; off < length; off += d[off]) {
        const uint8_t *p = d + off;
        assert(p[0] >= 2u && off + p[0] <= length);
        if (p[1] == 4) {
            iface = p[2];
            alt = p[3];
            assert(iface < d[4]);
            seen |= 1u << iface;
            audio_if = p[5] == 1 && p[6] == 2;
            if (p[5] == 1 && p[6] == 3) {
                assert(iface == AUD_IF + 1u + receive + transmit);
                midi++;
            }
            if (p[5] == 2) {
#if FELUCCA_USB_LAYOUT == 1
                assert(iface == 0u);
#else
                assert(iface == AUD_IF + 2u + receive + transmit);
#endif
                serial++;
            }
        }
        if (p[1] == 0x24 && p[2] == 1 && iface == AUD_IF) {
            assert(p[0] == 9u + receive + transmit);
            assert(p[5] == p[0] + 21u * (receive + transmit) && p[7] == 1u + receive + transmit);
            for (uint32_t i = 0; i < p[7]; i++) assert(p[8 + i] == AUD_IF + i + 1u);
        }
        if (p[1] == 0x24 && p[2] == 1 && audio_if && alt == 1u)
            assert(p[3] == (transmit && iface == UAC_AS_IF ? 2u : 3u));
        if (p[1] == 5 && p[2] == 0x84) {
            assert(audio_if && alt == 1 && iface == UAC_AS_IF);
            ep_in++;
        }
        if (p[1] == 5 && p[2] == 0x04) {
            assert(audio_if && alt == 1 && iface == SAMPLE_RX_IF);
            ep_out++;
        }
    }
    assert(seen == (1u << d[4]) - 1u && midi == 1u && serial == USB_CDC_ON);
    assert(ep_out == (uint32_t)receive && ep_in == (uint32_t)transmit);
}

int main(void)
{
    check_mic_ep0();
    check_microphone();
    uint32_t off, seen[8] = {0}, stream = 0, midi = 0, input = 0, output = 0, cur = 99, alt = 0;
    const uint8_t *d = CFG_DESC;
    assert((d[2] | d[3] << 8) == sizeof CFG_DESC);
    assert(d[4] == 4u + 2u * T_CDC);
    for (off = 0; off < sizeof CFG_DESC; off += d[off]) {
        const uint8_t *p = d + off;
        assert(p[0] >= 2 && off + p[0] <= sizeof CFG_DESC);
        if (p[1] == 4) {
            cur = p[2]; alt = p[3]; assert(cur < 8); seen[cur] = 1;
            if (p[5] == 1 && p[6] == 3) { midi++; assert(cur == AUD_IF + 3); }
            if (cur == SAMPLE_RX_IF) { assert(p[5] == 1 && p[6] == 2); assert(p[4] == alt); stream++; }
        }
        if (p[1] == 0x24 && p[2] == 1 && cur == AUD_IF) {
            assert(p[0] == 11 && p[5] == 53 && p[7] == 3);
            assert(p[8] == AUD_IF + 1 && p[9] == SAMPLE_RX_IF && p[10] == AUD_IF + 3);
        }
        if (cur == SAMPLE_RX_IF && alt == 1) {
            if (p[1] == 0x24 && p[2] == 1) assert(p[3] == 3); /* linked to USB input terminal */
            if (p[1] == 0x24 && p[2] == 2) assert(p[0] == 11 && p[4] == 2 && p[5] == 2 && p[6] == 16 && p[7] == 1 && p[8] == 0x44 && p[9] == 0xAC);
            if (p[1] == 5) { assert(p[2] == 0x04 && p[3] == 0x09 && p[4] == 196 && p[6] == 1); output++; }
        }
        if (p[1] == 5 && p[2] == 0x84) input++;
    }
    assert(stream == 2 && midi == 1 && input == 1 && output == 1);
    for (off = 0; off < d[4]; off++) assert(seen[off]);
    assert(DEV_DESC[13] == 4 && sizeof STR2 == 24);
    for (uint32_t cdc_on = 0; cdc_on <= T_CDC; cdc_on++) {
#if FELUCCA_CDC
        usb_cdc_switch(cdc_on);
#endif
        check_audio_profile(USB_AUDIO_FROM_PC, 1, 0);
        check_audio_profile(USB_AUDIO_TO_PC, 0, 1);
        check_audio_profile(USB_AUDIO_OFF, 0, 0);
        check_audio_profile(USB_AUDIO_BOTH, 1, 1);
    }
    int16_t pcm[98]; for (off = 0; off < 98; off++) pcm[off] = (int16_t)(off * 700u - 32768u);
    ur_stream(1); assert(input_on == 1);
    ur_accept(pcm, 196, 0); assert(frames == 49 && !memcmp(received, pcm, sizeof pcm));
    ur_accept(pcm, 197, 0); ur_accept(pcm, 195, 0); ur_accept(pcm, 196, 4);
    assert(faults == 3 && frames == 49);
    ur_stream(0); ur_accept(pcm, 196, 0); assert(!input_on && frames == 49);
    puts("USB sampler: four profiles, audio terminals, MIDI/CDC, 44.1k stereo PCM and packet errors OK");
    return 0;
}
