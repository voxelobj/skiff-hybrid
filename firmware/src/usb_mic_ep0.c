/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Kerem Kilic (Ellic Studio)
 * Copyright (C) 2026 Adrien Tibi (Recursive Field Instruments)
 * EP0 control transfer adapted from Felucca BSP. See LICENSING.md. */

enum { EP0_READY = 1, EP0_REQUEST = 0x20, EP0_NAK_TIMEOUT = 0x80 };

static int uh_csr0(uint32_t set, uint32_t clear, uint32_t retry_in)
{
    uint32_t start = fm1_ms;
    for (;;) {
        uint32_t csr = sie_rd(S_CSR0);
        if ((csr & 0x14u) || fm1_ms - start >= 500u) {   /* STALL, bus error or deadline */
            sie_wr(S_CSR0, 0);
            return 0;
        }
        if (csr & EP0_NAK_TIMEOUT) {
            /* Clear the timed-out request before reissuing IN. SETUP,
             * OUT data and status failures are recovered by the caller. */
            sie_wr(S_CSR0, 0);
            if (!retry_in)
                return 0;
            sie_wr(S_CSR0, EP0_REQUEST);
            fm1_wdt_feed();
            continue;
        }
        if ((csr & set) == set && !(csr & clear))
            return 1;
        fm1_wdt_feed();
    }
}

/* Returns the count on success, or the negative status for the failed phase.
 * The OUT data stage for UAC1 SET_CUR fits one EP0 packet. */
static int uh_ctl(uint8_t addr, uint8_t rt, uint8_t rq, uint16_t val, uint16_t idx, uint16_t len, uint8_t *data,
                  uint8_t mps)
{
    uint32_t got = 0;
    sie_wr(S_FADDR, addr);
    sie_wr(S_INDEX, 0);
    ep0buf[0] = rt;
    ep0buf[1] = rq;
    ep0buf[2] = (uint8_t)val;
    ep0buf[3] = (uint8_t)(val >> 8);
    ep0buf[4] = (uint8_t)idx;
    ep0buf[5] = (uint8_t)(idx >> 8);
    ep0buf[6] = (uint8_t)len;
    ep0buf[7] = (uint8_t)(len >> 8);
    fm1_usb_ep0_send(ep0buf, 8);
    sie_wr(S_CSR0, 0x0au);                             /* SetupPkt | TxPktRdy */
    if (!uh_csr0(0, 2u, 0))
        return -USB_MIC_EP0_SETUP;
    if (rt & 0x80u) {
        if (len)
            sie_wr(S_CSR0, EP0_REQUEST);
        while (got < len) {
            if (!uh_csr0(EP0_READY, 0, 1))
                return -USB_MIC_EP0_DATA;
            uint32_t count = sie_rd(S_COUNT0);
            if (count > mps) {
                sie_wr(S_CSR0, 0);
                return -USB_MIC_EP0_DATA_LENGTH;
            }
            fm1_usb_rx_sync();
            uint32_t n = count < len - got ? count : len - got;
            memcpy(data + got, ep0buf, n);
            got += n;
            if (count < mps || got == len) {
                sie_wr(S_CSR0, 0);
                break;
            }
            sie_wr(S_CSR0, EP0_REQUEST);                /* release the received packet and request the next */
        }
        fm1_usb_ep0_send(ep0buf, 0);                    /* EP0 DMA length: zero-length OUT status */
        sie_wr(S_CSR0, 0x42u);                         /* StatusPkt | TxPktRdy */
        if (!uh_csr0(0, 2u, 0))
            return -USB_MIC_EP0_STATUS;
    } else {
        if (len) {
            if (len > mps)
                return -USB_MIC_EP0_DATA;
            memcpy(ep0buf, data, len);
            fm1_usb_ep0_send(ep0buf, len);
            sie_wr(S_CSR0, 2u);                        /* OUT data: TxPktRdy */
            if (!uh_csr0(0, 2u, 0))
                return -USB_MIC_EP0_DATA;
            got = len;
        }
        sie_wr(S_CSR0, 0x60u);                         /* StatusPkt | ReqPkt */
        if (!uh_csr0(EP0_READY, 0, 0))
            return -USB_MIC_EP0_STATUS;
        sie_wr(S_CSR0, 0);
    }
    return (int)got;
}

/* The first eight bytes describe EP0's packet size. The scratch buffer is
 * always 64 bytes, including for requests shorter than the device's MPS. */
static int uh_device_header(uint8_t addr, uint8_t length, uint8_t *descriptor, int16_t *detail)
{
    int n = uh_ctl(addr, 0x80, 6, 0x0100, 0, length, descriptor, 64);
    *detail = (int16_t)n;
    if (n < 0)
        return n;
    if (n < 8 || descriptor[0] != 18u || descriptor[1] != 1u)
        return -USB_MIC_DEVICE_HEADER;
    uint8_t mps = descriptor[7];
    return mps == 8u || mps == 16u || mps == 32u || mps == 64u ? mps : -USB_MIC_DEVICE_HEADER;
}

/* A zero first_len tries SET_ADDRESS before asking for the header. SET_ADDRESS
 * has no data stage, so it can run before the device's EP0 MPS is known. */
static int uh_identify(uint8_t addr, uint8_t first_len, uint8_t *descriptor, int16_t *detail)
{
    int mps = first_len ? uh_device_header(0, first_len, descriptor, detail) : 8;
    if (mps < 0)
        return mps;
    uh_wait(20);
    int n = uh_ctl(0, 0x00, 5, addr, 0, 0, 0, mps);
    *detail = (int16_t)n;
    if (n < 0)
        return -USB_MIC_ADDRESS;
    uh_wait(20);
    if (!first_len) {
        mps = uh_device_header(addr, 8, descriptor, detail);
        if (mps < 0)
            return mps;
    }
    n = uh_ctl(addr, 0x80, 6, 0x0100, 0, 18, descriptor, mps);
    *detail = (int16_t)n;
    if (n != 18 || descriptor[0] != 18u || descriptor[1] != 1u || descriptor[7] != mps)
        return -USB_MIC_DEVICE_DESC;
    return mps;
}
