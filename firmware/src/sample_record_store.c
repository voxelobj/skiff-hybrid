/* SPDX-License-Identifier: GPL-3.0-only */
/* Hybrid: only the selected SAMPLE bank, FSMP header published last. */
#if FELUCCA_SAMPLER
/* The full ADPCM stream stays in the bank. Zones share it, each starting from
 * the decoder state at its own cut, so edits never copy or re-encode audio. */
static void sample_record_zones(smp_user_hdr_t *header)
{
    uint32_t pending = (1u << header->nz) - 1u, pos = 0;
    int32_t pc[2] = {0, 0};
    while (pending) {
        uint32_t i, first = 0, start = srec.n;
        for (i = 0; i < header->nz; i++) {
            uint32_t next = sr_ranges[srec.slices ? i + 1u : 0u].start;
            if ((pending & (1u << i)) && next < start) {
                start = next;
                first = i;
            }
        }
        while (pos < start)
            adpcm_data_next(SR_DATA, &pos, pc);
        uint32_t end = sr_ranges[srec.slices ? first + 1u : 0u].end;
        uint8_t note = srec.slices ? 53u + SMP_PAD_KEYS[first] : 60u;
        header->zone[first] = (smp_zone_t){0, end, start, end - 1u,
            65536u / SR_DECIMATION[srec.quality], note * 16, pc[0], pc[1],
            srec.slices ? note : 0, srec.slices ? note : 127, SMP_TRIM_ZONE};
        pending &= ~(1u << first);
        fm1_wdt_feed();
    }
}

static int sample_record_load(void)
{
    const smp_user_hdr_t *h = (const smp_user_hdr_t *)smp_user_xip(srec.slot);
    uint32_t quality, n, start, end;
    int edited = (h->rsv & ~1u) == SMP_TRIM_META;
    if (!usr_nz[srec.slot] || memcmp(h->name, "USB TAKE", 8) ||
        (h->nz != 1u && (!edited || h->nz != 16u)) || !h->data_len)
        return -1;
    for (quality = 0; quality < sizeof SR_DECIMATION; quality++)
        if (h->zone[0].rate == 65536u / SR_DECIMATION[quality])
            break;
    if (quality == sizeof SR_DECIMATION)
        return -1;
    n = edited ? h->data_len * 2u - (h->rsv & 1u) : h->zone[0].n;
    start = edited ? h->rsv2[0] : 0u;
    end = edited ? h->rsv2[1] : n;
    uint32_t gain = smp_saved_normalize(h);
    if (gain)
        end &= SMP_TRIM_MASK;
    if (start >= end || end > n || (n + 1u) / 2u != h->data_len)
        return -1;
    for (uint32_t i = 0; i < h->nz; i++)
        if (h->zone[i].ls < start || h->zone[i].n > end || h->zone[i].off ||
            (edited && h->zone[i].looped != SMP_TRIM_ZONE))
            return -1;
    memcpy(SR_DATA, (const uint8_t *)h + SMP_USER_DATA, h->data_len);
    if (st_crc32(SR_DATA, h->data_len) != h->crc)
        return -1;
    srec.quality = quality;
    srec.n = n;
    srec.seed[0] = srec.seed[1] = 0;
    srec.peak_known = 0;
    srec.normalize = gain != 0;
    sr_ranges[0] = (sr_range_t){start, end};
    sample_record_split();
    srec.slices = h->nz == 16u;
    if (srec.slices)
        for (uint32_t i = 0; i < 16u; i++)
            sr_ranges[i + 1u] = (sr_range_t){h->zone[i].ls, h->zone[i].n};
    srec.fault = srec.confirm = 0;
    srec.state = SR_TAKE;
    return 0;
}

static int sample_record_erase_sectors(uint32_t base, uint32_t bytes)
{
    usr_nz[srec.slot] = 0;
    for (uint32_t i = 0; i < 16u; i++)
        usr_zone[srec.slot][i].n = 0;
    for (uint32_t off = 0; off < bytes; off += 4096u) {
        int rc = st_erase(base + off);
        fm1_wdt_feed();
        if (rc)
            return rc;
    }
    return 0;
}

static int sample_record_clear_bank(void)
{
    if (!flash_ok || !sample_modal || srec.pad_pending || transport_busy() ||
        srec.slot >= SMP_USER_SLOTS || !SMP_USER_HAS(srec.slot))
        return -1;
    int rc = sample_record_erase_sectors(SMP_USER_BASE + srec.slot * SMP_USER_SIZE, SMP_USER_SIZE);
    smp_user_scan(srec.slot);
    return rc;
}

static int sample_record_commit(const smp_user_hdr_t *header, uint32_t header_bytes, uint32_t erase_bytes)
{
    uint8_t verify[256];
    uint32_t bytes = header->data_len, base, off;
    if (!flash_ok || !sample_modal || !bytes || bytes > SMP_USER_SIZE - SMP_USER_DATA ||
        srec.slot >= SMP_USER_SLOTS || !SMP_USER_HAS(srec.slot) || transport_busy())
        return -1;
    base = SMP_USER_BASE + srec.slot * SMP_USER_SIZE;
    if (base < SMP_USER_BASE || base + SMP_USER_SIZE > SMP_USER_BASE + SMP_USER_SLOTS * SMP_USER_SIZE)
        return -1;
    int rc = sample_record_erase_sectors(base, erase_bytes);
    for (off = 0; off < bytes && !rc; off += sizeof verify) {
        uint32_t k = bytes - off < sizeof verify ? bytes - off : sizeof verify;
        rc = st_prog(base + SMP_USER_DATA + off, SR_DATA + off, k);
        if (!rc) rc = st_read(base + SMP_USER_DATA + off, verify, k);
        if (!rc && memcmp(verify, SR_DATA + off, k)) rc = -1;
        fm1_wdt_feed();
    }
    const uint8_t *meta = (const uint8_t *)header;
    if (!rc) rc = st_prog(base + 4u, meta + 4u, header_bytes - 4u);
    for (off = 4u; off < header_bytes && !rc; off += sizeof verify) {
        uint32_t k = header_bytes - off < sizeof verify ? header_bytes - off : sizeof verify;
        rc = st_read(base + off, verify, k);
        if (!rc && memcmp(verify, meta + off, k)) rc = -1;
    }
    if (!rc) rc = st_prog(base, &header->magic, 4u);
    smp_user_scan(srec.slot);
    if (rc || !usr_nz[srec.slot]) return -1;
    trk[srec.track].p[P_E0] = (int16_t)(SMP_NSETS + srec.slot);
    trk[srec.track].p[P_E3] = 0;
    trk[srec.track].user = 0;
    autosave_soon();
    return 0;
}

static int sample_record_save(void)
{
    smp_user_hdr_t header = {0};
    uint32_t n = srec.n, bytes = (n + 1u) / 2u;
    if (srec.state != SR_TAKE || srec.fault || !n || n > SR_MAX_SAMPLES)
        return -1;
    header.magic = SMP_USER_MAGIC;
    header.version = 1;
    header.nz = srec.slices ? 16u : 1u;
    header.rsv = SMP_TRIM_META | (n & 1u);
    memcpy(header.name, "USB TAKE", 8);
    header.data_len = bytes;
    header.crc = st_crc32(SR_DATA, bytes);
    header.rsv2[0] = sr_ranges[0].start;
    header.rsv2[1] = sr_ranges[0].end;
    uint32_t gain = sample_record_norm_gain();
    if (gain)
        header.rsv2[1] |= SMP_NORM_TAG | (gain << SMP_TRIM_BITS);
    sample_record_zones(&header);
    return sample_record_commit(&header, sizeof header, SMP_USER_SIZE);
}

/* On SAVE, keep the selected cut and pack the other pads after it. */
static smp_pad_bank_t sr_pad_header;
static uint32_t sr_pad_erase_bytes;

static const smp_pad_bank_t *sample_record_pad_bank(void)
{
    return (const smp_pad_bank_t *)smp_user_xip(srec.slot);
}

static uint32_t sample_record_pad_mask(void)
{
    uint32_t mask = 0;
    const smp_pad_bank_t *bank = sample_record_pad_bank();
    if (usr_pads[srec.slot] && usr_nz[srec.slot])
        for (uint32_t i = 0; i < bank->fsmp.nz; i++) {
            uint32_t key = (uint32_t)bank->fsmp.zone[i].lo - 53u;
            if (key < 27u)
                mask |= 1u << key;
        }
    return mask;
}

static uint32_t sample_record_pad_space(void)
{
    const smp_pad_bank_t *bank = sample_record_pad_bank();
    uint32_t bytes = SMP_USER_SIZE - SMP_USER_DATA, note = 53u + SMP_PAD_KEYS[srec.pad];
    if (!usr_nz[srec.slot])
        return bytes * 2u;
    if (!usr_pads[srec.slot])
        return 0;
    for (uint32_t i = 0; i < bank->fsmp.nz; i++) {
        const smp_zone_t *z = &bank->fsmp.zone[i];
        if (z->lo != note) {
            uint32_t n = (z->n + 1u) / 2u;
            if (n > bytes)
                return 0;
            bytes -= n;
        }
    }
    return bytes * 2u;
}

static int sample_record_pad_load(void)
{
    const smp_pad_bank_t *bank = sample_record_pad_bank();
    uint32_t note = 53u + SMP_PAD_KEYS[srec.pad];
    if (!usr_nz[srec.slot] || !usr_pads[srec.slot])
        return -1;
    for (uint32_t i = 0; i < bank->fsmp.nz; i++) {
        const smp_zone_t *z = &bank->fsmp.zone[i];
        if (z->lo != note)
            continue;
        uint32_t quality = 0;
        while (quality < NELEM(SR_DECIMATION) && z->rate != 65536u / SR_DECIMATION[quality])
            quality++;
        if (quality == NELEM(SR_DECIMATION))
            return -1;
        memcpy(SR_DATA, (const uint8_t *)bank + SMP_USER_DATA + z->off, (z->n + 1u) / 2u);
        srec.quality = quality;
        srec.n = z->n;
        /* Legacy takes start at 0/0, with the saved state at the cut instead. */
        srec.seed[0] = z->ls ? 0 : z->pred;
        srec.seed[1] = z->ls ? 0 : z->idx;
        srec.peak_known = srec.pad_dirty = srec.fault = 0;
        srec.pad_gain = bank->gain[i] <= SMP_NORM_MAX ? bank->gain[i] : 0;
        srec.normalize = srec.pad_gain != 0;
        sr_ranges[0] = (sr_range_t){z->ls, z->le + 1u};
        srec.state = SR_TAKE;
        return 0;
    }
    return -1;
}

/* IMA codes are low nibble first. Shift an odd START without re-encoding. */
static void sample_record_pad_crop(sr_range_t cut)
{
    if (!cut.start && cut.end == srec.n)
        return;
    const uint8_t *src = SR_DATA + cut.start / 2u;
    uint32_t n = cut.end - cut.start, shift = (cut.start & 1u) * 4u;
    for (uint32_t i = 0; i < n / 2u; i++) {
        uint32_t byte = src[i] >> shift;
        if (shift)
            byte |= (uint32_t)src[i + 1u] << 4;
        SR_DATA[i] = (uint8_t)byte;
    }
    if (n & 1u)
        SR_DATA[n / 2u] = (uint8_t)((src[n / 2u] >> shift) & 15u);
}

static int sample_record_pad_save(void)
{
    smp_user_hdr_t *header = &sr_pad_header.fsmp;
    if (!srec.pad_pending) {
        sr_range_t cut = sr_ranges[0];
        uint32_t n = cut.end - cut.start, bytes = (n + 1u) / 2u, note = 53u + SMP_PAD_KEYS[srec.pad], pos = 0;
        if (!sample_record_pad_can_save() || srec.fault || cut.start >= cut.end ||
            cut.end > srec.n || n > sample_record_pad_space())
            return -1;
        const smp_pad_bank_t *old = sample_record_pad_bank();
        const uint8_t *audio = (const uint8_t *)old + SMP_USER_DATA;
        const uint8_t *sources[16];
        uint32_t old_count = usr_pads[srec.slot] ? usr_nz[srec.slot] : 0u;
        uint32_t old_bytes = old_count ? old->fsmp.data_len : 0u;
        if (old_count && st_crc32(audio, old_bytes) != old->fsmp.crc)
            return -1;
        memset(&sr_pad_header, 0, sizeof sr_pad_header);
        header->magic = SMP_USER_MAGIC;
        header->version = 1;
        header->nz = 1;
        header->rsv = SMP_PADS_META;
        memcpy(header->name, "USB PADS", 8);
        int32_t pcm[2] = {srec.seed[0], srec.seed[1]};
        while (pos < cut.start) {
            adpcm_data_next(SR_DATA, &pos, pcm);
            if (!(pos & 4095u))
                fm1_wdt_feed();
        }
        header->zone[0] = (smp_zone_t){0, n, 0, n - 1u,
            65536u / SR_DECIMATION[srec.quality], note * 16, pcm[0], pcm[1], note, note, SMP_TRIM_ZONE};
        sr_pad_header.gain[0] = (uint16_t)sample_record_norm_gain();
        for (uint32_t i = 0; i < old_count; i++) {
            const smp_zone_t *z = &old->fsmp.zone[i];
            if (z->lo == note)
                continue;
            uint32_t size = (z->n + 1u) / 2u, dst = header->nz;
            if (dst >= 16u || size > SMP_USER_SIZE - SMP_USER_DATA - bytes)
                return -1;
            header->zone[dst] = *z;
            header->zone[dst].off = bytes;
            sr_pad_header.gain[dst] = old->gain[i];
            sources[dst] = audio + z->off;
            header->nz++;
            bytes += size;
        }
        sample_record_pad_crop(cut);
        for (uint32_t i = 1; i < header->nz; i++) {
            const smp_zone_t *z = &header->zone[i];
            memcpy(SR_DATA + z->off, sources[i], (z->n + 1u) / 2u);
            fm1_wdt_feed();
        }
        header->data_len = bytes;
        header->crc = st_crc32(SR_DATA, bytes);
        uint32_t erase = old_bytes > bytes ? old_bytes : bytes;
        sr_pad_erase_bytes = (SMP_USER_DATA + erase + 4095u) & ~4095u;
        srec.n = n;
        sr_ranges[0] = (sr_range_t){0, n};
        srec.seed[0] = pcm[0];
        srec.seed[1] = pcm[1];
        srec.pad_gain = sr_pad_header.gain[0];
        srec.pad_pending = 1;
    }
    if (sample_record_commit(header, sizeof sr_pad_header, sr_pad_erase_bytes))
        return -1;
    srec.pad_pending = 0;
    return 0;
}
#endif
