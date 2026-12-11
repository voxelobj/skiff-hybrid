/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Copyright (C) 2026 Adrien Tibi (Recursive Field Instruments)
 * Bus and hub enumeration adapted from Felucca BSP chip/usb_host.c
 * at 1469240242ff4bd7a5d8b0fe4ea910cb3c894daa. See LICENSING.md.
 * Hybrid changes: UAC1 mic enumeration, isochronous IN and sampler hand-off. */
#include "usb_mic_desc.h"
#include "usb_mic_pcm.h"

enum { S_DEVCTL = 15, S_RXTYPE = 26, S_RXINTERVAL = 27 };
enum { UH_POWER_FS = 0x40, UH_POWER_RESET = 8 };
#define UH_FIRST_ADDR 2u
#define UH_ROOT_TRIES 3u
#define UH_STREAM_EP 1u

static int16_t uh_rx[130] __attribute__((section(".ramx"), aligned(4)));
static uint8_t uh_cfg[1024];
static struct {
    uint8_t want, on, seen, next_addr, dev, tried;
    uint8_t hub_addr, hub_mps, hub_ports, hub_poll_port;
    uint8_t line_idle, probe_error, saw_frame, retry_pending, retry_used;
    volatile uint8_t run, status;
    int16_t probe_detail;
    uint16_t last_frame;
    uint32_t t_ms, retry_ms, hub_poll_ms, last_pcm;
    usb_mic_desc_t stream;
    usb_mic_pcm_t convert;
} uh;

static uint32_t usb_mic_status(void)
{
    return !uh.want ? USB_MIC_OFF : !uh.on ? USB_MIC_WAIT : uh.status;
}

static void usb_mic_select(uint32_t on)
{
    uh.want = on != 0u;
}

static int32_t usb_mic_detail(void)
{
    return uh.status >= USB_MIC_DEVICE_HEADER && uh.status <= USB_MIC_CONFIG_DESC ? uh.probe_detail : USB_MIC_NO_DETAIL;
}

static void uh_wait(uint32_t ms)
{
    uint32_t start = fm1_ms;
    while (fm1_ms - start < ms)
        fm1_wdt_feed();
}

#include "usb_mic_ep0.c"

static int uh_hub_probe(uint8_t addr, uint8_t mps, uint8_t cfgval, usb_mic_desc_t *m);

/* The device at address 0 (just reset): give it an address, read its configuration, and if it has a USB Audio Class 1 capture
 * interface select it. 1 = found, 0 = no (including a hub below depth 0 and a device that fails). */
static int uh_probe(uint8_t depth, uint8_t first_len, usb_mic_desc_t *m)
{
    uint8_t descriptor[64], addr = uh.next_addr++;
    uint32_t total;
    int mps = uh_identify(addr, first_len, descriptor, &uh.probe_detail);
    if (mps < 0) {
        uh.probe_error = (uint8_t)-mps;
        return 0;
    }
    uint8_t cls = descriptor[4];
    uh.probe_error = USB_MIC_CONFIG_HEADER;
    int r = uh_ctl(addr, 0x80, 6, 0x0200, 0, 9, uh_cfg, mps);
    if (r < 9)                                         /* some devices answer the longer request only */
        r = uh_ctl(addr, 0x80, 6, 0x0200, 0, 255, uh_cfg, mps);
    uh.probe_detail = (int16_t)r;
    if (r < 9 || uh_cfg[0] != 9u || uh_cfg[1] != 2u)
        return 0;
    total = (uint32_t)(uh_cfg[2] | uh_cfg[3] << 8);
    if (total < 9u || total > sizeof uh_cfg)
        return 0;
    if ((uint32_t)r < total) {
        uh.probe_error = USB_MIC_CONFIG_DESC;
        r = uh_ctl(addr, 0x80, 6, 0x0200, 0, (uint16_t)total, uh_cfg, mps);
        uh.probe_detail = (int16_t)r;
        if (r < (int)total)
            return 0;
    }
    if (cls == 9u) {                                    /* a hub */
        uh.probe_error = USB_MIC_HUB;
        return depth == 0u ? uh_hub_probe(addr, mps, uh_cfg[5], m) : 0;
    }
    uh.probe_error = USB_MIC_FORMAT;
    if (!usb_mic_parse(uh_cfg, total, m))
        return 0;
    uh.probe_error = USB_MIC_CONFIG;
    if (uh_ctl(addr, 0x00, 9, m->cfg, 0, 0, 0, mps) < 0)   /* SET_CONFIGURATION */
        return 0;
    uh.probe_error = USB_MIC_INTERFACE;
    if (m->alt && uh_ctl(addr, 0x01, 11, m->alt, m->iface, 0, 0, mps) < 0)   /* SET_INTERFACE */
        return 0;
    if (m->sampling_ctl) {
        uint32_t rate = m->rate48 ? 48000u : 44100u;
        uint8_t hz[3] = {(uint8_t)rate, (uint8_t)(rate >> 8), 0};
        uh.probe_error = USB_MIC_RATE;
        if (uh_ctl(addr, 0x22, 1, 0x0100, m->ep, sizeof hz, hz, mps) < 0)
            return 0;
    }
    uh.dev = addr;
    return 1;
}

/* Probe only this downstream port; keep the hub and the other devices configured. Each port reuses its
 * address on reconnect, so repeated hot-plugs cannot exhaust the USB address space. */
static int uh_hub_port_probe(uint8_t p, uint32_t st, usb_mic_desc_t *m)
{
    uint8_t b[4], addr = uh.hub_addr, mps = uh.hub_mps;
    uint32_t t;
    if (!(st & 0x0001u) || (st & 0x0600u))              /* require a full-speed device */
        return 0;
    if (uh_ctl(addr, 0x23, 3, 4, p, 0, 0, mps) < 0)    /* SET_FEATURE(PORT_RESET) */
        return 0;
    t = fm1_ms;
    for (;;) {
        if (uh_ctl(addr, 0xA3, 0, 0, p, 4, b, mps) >= 4 && (b[2] & 0x10u))   /* C_PORT_RESET */
            break;
        if (fm1_ms - t > 500u)
            return 0;
        uh_wait(10);
    }
    uh_ctl(addr, 0x23, 1, 20, p, 0, 0, mps);            /* CLEAR_FEATURE(C_PORT_RESET) */
    if (uh_ctl(addr, 0xA3, 0, 0, p, 4, b, mps) < 4 || !(b[0] & 0x02u))   /* enabled? */
        return 0;
    uh_wait(20);                                        /* reset recovery */
    uh.next_addr = (uint8_t)(UH_FIRST_ADDR + p);
    return uh_probe(1, 8, m);
}

/* Read and acknowledge connection changes, including disconnects and unsupported devices. An unresponsive
 * hub is left alone until root unplug/replug, rather than repeating a blocking control timeout forever. */
static int uh_hub_status(uint8_t p, uint8_t *b)
{
    if (uh_ctl(uh.hub_addr, 0xA3, 0, 0, p, 4, b, uh.hub_mps) < 4 ||
        ((b[2] & 1u) && uh_ctl(uh.hub_addr, 0x23, 1, 16, p, 0, 0, uh.hub_mps) < 0)) {
        uh.hub_addr = 0;
        return 0;
    }
    return 1;
}

/* Configure and power the root hub once. After the initial scan, idle polling uses connection-change bits. */
static int uh_hub_probe(uint8_t addr, uint8_t mps, uint8_t cfgval, usb_mic_desc_t *m)
{
    uint8_t b[16], ports, p;                            /* (the hub descriptor is 9 bytes with <= 7 ports) */
    uint32_t good;
    if (uh_ctl(addr, 0x00, 9, cfgval, 0, 0, 0, mps) < 0)
        return 0;
    if (uh_ctl(addr, 0xA0, 6, 0x2900, 0, 9, b, mps) < 7)   /* hub descriptor */
        return 0;
    ports = b[2] > 7u ? 7u : b[2];
    good = (uint32_t)b[5] * 2u;                         /* bPwrOn2PwrGood, in 2 ms */
    for (p = 1; p <= ports; p++)
        uh_ctl(addr, 0x23, 3, 8, p, 0, 0, mps);         /* SET_FEATURE(PORT_POWER) */
    uh_wait((good < 100u ? 100u : good) + 100u);        /* power good, then the devices announce themselves */
    uh.hub_addr = addr;
    uh.hub_mps = mps;
    uh.hub_ports = ports;
    uh.hub_poll_port = 1;
    uh.hub_poll_ms = fm1_ms;
    uh.probe_error = USB_MIC_WAIT;
    for (p = 1; p <= ports; p++) {
        if (!uh_hub_status(p, b))
            return 0;
        if (uh_hub_port_probe(p, (uint32_t)(b[0] | b[1] << 8), m))
            return 1;
    }
    return 0;
}

static void uh_start_ep(const usb_mic_desc_t *m)
{
    uh.stream = *m;
    uh.convert = (usb_mic_pcm_t){0};
    uh.saw_frame = 0;
    uh.last_pcm = fm1_ms;
    sie_wr(S_FADDR, uh.dev);
    sie_wr(S_INDEX, UH_STREAM_EP);
    fm1_usb_ep_rxbuf(UH_STREAM_EP, uh_rx);
    sie_wr(S_RXMAXP, 0xffu);                           /* AC79 DMA maximum, as in device mode */
    sie_wr(S_RXCSR1, 0x90u);                           /* flush and clear toggle */
    sie_wr(S_RXCSR2, 0);
    sie_wr(S_RXTYPE, 0x90u | (m->ep & 15u));           /* full-speed isochronous, target IN endpoint */
    sie_wr(S_RXINTERVAL, 1u);
    uh.last_frame = (uint16_t)sie_rd(S_FRAME1);
    sie_wr(S_RXCSR1, 0x20u);                           /* arm the first IN before handing the SIE to TIMER5 */
    uh.status = USB_MIC_STARTING;
    RING_PUBLISH();
    uh.run = 1;
}

/* the controller's port as a host with nothing attached yet */
static void uh_host_up(void)
{
    usb.timeouts = 0;
    fm1_usb_reset();
    uh_wait(25);
    fm1_usb_host_attach(ep0buf);
    uh_wait(25);
    sie_wr(S_INTRUSBE, 0);
    sie_wr(S_INTRTX1E, 0);
    sie_wr(S_INTRTX2E, 0);
    sie_wr(S_INTRRX1E, 0);
    sie_wr(S_INTRRX2E, 0);
    fm1_usb_ep_enable(0x1Fu);
    sie_wr(S_FADDR, 0);
    sie_wr(S_POWER, UH_POWER_FS);
    sie_wr(S_DEVCTL, 0x03u);                            /* session + host request */
    uh.seen = 0;
    uh.line_idle = 0;
    uh.hub_addr = 0;
}

/* a device is on the line: reset the bus and find the microphone endpoint */
static int uh_retryable(uint32_t status)
{
    return (status >= USB_MIC_EP0_SETUP && status <= USB_MIC_CONFIG_DESC) ||
           (status >= USB_MIC_CONFIG && status <= USB_MIC_RATE) ||
           status == USB_MIC_NO_FRAMES || status == USB_MIC_NO_AUDIO;
}

static void uh_connect(void)
{
    usb_mic_desc_t m;
    uint32_t t;
    int ok = 0;
    uint8_t furthest = USB_MIC_WAIT;
    int16_t detail = USB_MIC_NO_DETAIL;
    if (sie_rd(S_DEVCTL) & 0x20u) {                     /* low speed (FSDev is bit 6, LSDev bit 5) */
        uh.status = USB_MIC_SPEED;
        uh.tried = 1;
        return;
    }
    /* Keep each failed control sequence separate with a bus reset. Some
     * peripherals only return a usable header after SET_ADDRESS. */
    for (t = 0; t < UH_ROOT_TRIES; t++) {
        static const uint8_t request_len[UH_ROOT_TRIES] = {18, 0, 64};
        sie_wr(S_INDEX, 0);
        sie_wr(S_CSR0, 0);
        sie_wr(S_POWER, UH_POWER_FS | UH_POWER_RESET);
        uh_wait(50);
        sie_wr(S_POWER, UH_POWER_FS);
        fm1_usb_host_sie_enable();
        uh_wait(100u << t);
        sie_wr(S_INDEX, 0);
        sie_wr(S_CSR0, 0);
        fm1_usb_ep0_buf(ep0buf);
        uh.next_addr = UH_FIRST_ADDR;
        if ((ok = uh_probe(0, request_len[t], &m)))
            break;
        if (uh.probe_error >= furthest) {
            furthest = uh.probe_error;
            detail = uh.probe_detail;
        }
        if (uh.hub_addr || !uh_retryable(uh.probe_error))
            break;
    }
    if (ok) {
        uh.tried = 0;
        uh_start_ep(&m);
    } else {
        uh.status = furthest;
        uh.probe_detail = detail;
        uh.tried = 1;
    }
}

/* Main loop owns the controller until the streaming endpoint is published.
 * Port changes are applied after closing the settings menu, before device retry. */
static void usb_mic_task(uint32_t now)
{
    if (usb.detached)
        return;
    if (uh.want != uh.on) {
        usb.up = 0;
        uh.run = 0;
        RING_PUBLISH();
        usb.config = usb.suspended = usb.sx_on = 0;
        usb.e0_tx = usb.has_pend_addr = usb.rx_pend = 0;
        mo_r = mo_w;
#if FELUCCA_CDC
        cdc.dtr = cdc.e0_rx = cdc.rx_pend = 0;
#endif
#if FELUCCA_OTA
        so_r = so_w;
        sx_collect = sx_busy = sx_ready = 0;
#endif
        ur_e0_rx = uac.e0_rx = 0;
        ur_stream(0);
        uac_stream(0);
        fm1_usb_off();
        uh.on = uh.want;
        uh.status = uh.on ? USB_MIC_WAIT : USB_MIC_OFF;
        uh.tried = 0;
        uh.retry_pending = uh.retry_used = 0;
        if (uh.on)
            uh_host_up();
        else
            usb_reconnect_at = now + 250u;
        uh.retry_ms = fm1_ms;
        return;
    }
    if (!uh.on)
        return;
    if (uh.status == USB_MIC_LOST) {
        uh.tried = 0;
        uh.retry_used = 0;
        uh_host_up();
        uh.retry_ms = fm1_ms + 250u;
        uh.status = USB_MIC_WAIT;
        return;
    }
    if (uh.run)
        return;
    if (uh.retry_pending) {
        if ((int32_t)(now - uh.retry_ms) < 0)
            return;
        uh.retry_pending = 0;
        uh.tried = 0;
        uh_host_up();
        uh.retry_ms = fm1_ms;
        uh.status = USB_MIC_WAIT;
        return;
    }
    if (uh.tried && !uh.hub_addr && !uh.retry_used && uh_retryable(uh.status)) {
        /* One software detach for an attached mic that failed to start.
         * Wait in the main loop so the panel stays responsive. */
        uh.retry_pending = uh.retry_used = 1;
        uh.status = USB_MIC_RETRY;
        uh.retry_ms = now + 250u;
        fm1_usb_off();
        return;
    }
    if ((int32_t)(now - uh.t_ms) < 20 || (int32_t)(now - uh.retry_ms) < 0)
        return;
    uh.t_ms = now;
    if (!fm1_usb_line()) {
        uh.seen = 0;
        if (uh.line_idle < 5u) uh.line_idle++;
        if (uh.line_idle >= 5u) {                       /* debounce root disconnect while idle too */
            uh.tried = 0;
            uh.retry_used = 0;
            uh.hub_addr = 0;
            uh.status = USB_MIC_WAIT;
        }
        return;
    }
    uh.line_idle = 0;
    if (uh.tried) {
        if (uh.hub_addr && uh.hub_ports && (uint32_t)(now - uh.hub_poll_ms) >= 100u) {
            uint8_t b[4], p = uh.hub_poll_port;
            usb_mic_desc_t m;
            uh.hub_poll_ms = now;
            uh.hub_poll_port = p == uh.hub_ports ? 1u : (uint8_t)(p + 1u);
            if (uh_hub_status(p, b) && (b[2] & 1u) && (b[0] & 1u) && !(b[1] & 6u)) {
                uh_wait(100);                          /* newly attached device settles before port reset */
                if (uh_hub_status(p, b) && uh_hub_port_probe(p, (uint32_t)(b[0] | b[1] << 8), &m)) {
                    uh.tried = 0;
                    uh_start_ep(&m);
                } else
                    uh.status = uh.probe_error;
            }
        }
        return;                                        /* direct failures wait for root unplug/replug */
    }
    if (uh.seen < 5u) {                                 /* 100 ms of a steady line before the bus reset */
        uh.seen++;
        return;
    }
    uh.seen = 0;
    uh_connect();
}

/* TIMER5 owns the streaming endpoint. MUSB schedules the requested ISO
 * transaction on the frame. At most one request per frame and no busy waits. */
static __attribute__((noinline)) void usb_mic_poll(void)
{
    if (!uh.run)
        return;
    sie_wr(S_INDEX, UH_STREAM_EP);
    uint32_t csr = sie_rd(S_RXCSR1);
    if (csr & 1u) {
        uint32_t bytes = sie_rd(S_RXCOUNT1) | sie_rd(S_RXCOUNT2) << 8;
        uint32_t stride = 2u * uh.stream.channels;
        if (bytes && bytes <= uh.stream.max_packet && bytes <= 49u * stride && !(bytes % stride) && !(csr & 0x4cu)) {
            uh.last_pcm = fm1_ms;
            uh.status = USB_MIC_READY;
            sample_record_usb(1);
            if (sample_modal) {
                fm1_usb_rx_sync();
                if (!uh.stream.rate48 && uh.stream.channels == 2u)
                    sample_record_pcm(uh_rx, bytes / stride);
                else {
                    int16_t pcm[98];
                    uint32_t count = usb_mic_pcm(&uh.convert, pcm, uh_rx, bytes / stride,
                                                 uh.stream.channels, uh.stream.rate48);
                    sample_record_pcm(pcm, count);
                }
            }
        }
        sie_wr(S_RXCSR1, 0x10u);                       /* acknowledge the DMA packet and flush its FIFO slot */
    } else if (csr & 0x4cu) {
        sie_wr(S_RXCSR1, 0u);
    }
    uint32_t frame = sie_rd(S_FRAME1);
    if (frame != uh.last_frame)
        uh.saw_frame = 1;
    if (fm1_ms - uh.last_pcm >= (uh.status == USB_MIC_READY ? 150u : 750u)) {
        sie_wr(S_RXCSR1, 0u);                          /* cancel ReqPkt before returning the SIE to enumeration */
        uh.run = 0;
        sample_record_usb(0);
        if (uh.status == USB_MIC_READY)
            uh.status = USB_MIC_LOST;
        else {
            uh.tried = 1;
            uh.status = uh.saw_frame ? USB_MIC_NO_AUDIO : USB_MIC_NO_FRAMES;
        }
        return;
    }
    if (!(csr & 0x20u) && frame != uh.last_frame) {
        sie_wr(S_RXCSR1, 0x20u);                        /* ReqPkt */
        uh.last_frame = (uint16_t)frame;
    }
}
