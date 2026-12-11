/* SPDX-License-Identifier: GPL-3.0-only */
/* Hybrid EP4 OUT. Register programming and FIFO acknowledgement adapted from
 * Felucca BSP chip/usb.c (Leo Kuroshita, MPL-2.0), combined under MPL 2.0 3.3.
 * Unlike playback, capture consumes USB-clocked PCM directly, with no ring drift. */
#if USB_SAMPLE_RX
static uint32_t ur_packet[50] __attribute__((section(".ramx"), aligned(4))); /* 49 stereo frames + DMA padding */
static uint8_t ur_alt, ur_e0_rx;
static uint32_t ur_packets, ur_errors;

static void ur_reset(void)
{
    sie_wr(S_INDEX, 4);
    sie_wr(S_RXCSR1, 0x90);
    sie_wr(S_RXCSR2, 0x40);                      /* ISO, OUT has its own DMA buffer */
    sie_wr(S_RXMAXP, 0xFF);
}

static void ur_stream(uint32_t alt)
{
    ur_alt = (uint8_t)alt;
    sample_record_usb(alt);
}

/* Kept separate from the SIE for host-side transport and malformed-packet tests. */
static void ur_accept(const void *packet, uint32_t bytes, uint32_t bad)
{
    if (bad || bytes > 196u || bytes % 4u) {
        ur_errors++;
        sample_record_bad_packet();
        return;
    }
    if (!ur_alt) return;
    sample_record_usb(1);
    sample_record_pcm((const int16_t *)packet, bytes / 4u);
    ur_packets++;
}

static __attribute__((noinline)) void ur_service(void)
{
    uint32_t csr, bytes;
    sie_wr(S_INDEX, 4);
    csr = sie_rd(S_RXCSR1) | sie_rd(S_RXCSR2) << 8;
    if (!(csr & 1u)) return;
    bytes = sie_rd(S_RXCOUNT1) | sie_rd(S_RXCOUNT2) << 8;
    fm1_usb_rx_sync();
    ur_accept(ur_packet, bytes, csr & 0x0Cu);     /* ISO overrun / data error invalidate the take */
    csr = (csr & ~0x164u) | 0x10u;
    sie_wr(S_RXCSR1, csr & 0xFFu);
    sie_wr(S_RXCSR2, csr >> 8);
}
#endif
