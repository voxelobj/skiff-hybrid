/* SPDX-License-Identifier: GPL-3.0-only */
/* Hybrid: USB capture into the ordinary SAMPLE banks. The paused mixer lends
 * its delay line. No flash is touched until the user presses SAVE. */
#if FELUCCA_SAMPLER
enum { SR_OFF, SR_IDLE, SR_RECORD, SR_TAKE, SR_ERROR };
#define SR_MAX_SAMPLES ((SMP_USER_SIZE - SMP_USER_DATA) * 2u)
#define SR_DATA ((uint8_t *)dly_buf + SMP_USER_DATA)
#define SR_NORM_PEAK 23170u                        /* -3 dBFS */
static uint8_t sample_norm_pref = 1;
static const uint8_t SR_DECIMATION[] = {2, 4, 6};
static const uint16_t SR_RATE[] = {22050, 11025, 7350};
typedef struct { uint32_t start, end; } sr_range_t; /* end is exclusive */
_Static_assert(sizeof dly_buf >= SMP_USER_SIZE, "delay RAM holds one FSMP bank");
_Static_assert(SR_MAX_SAMPLES <= SMP_TRIM_MASK, "FSMP trim end fits beside the gain");
static struct {
    volatile uint32_t n, meter;
    uint32_t limit;
    volatile uint8_t state, usb_on, fault;
    uint8_t slot, track, confirm, pair, index, releasing, quality, slices, selected;
    uint8_t normalize, peak_known, pad_mode, pad, pad_dirty, pad_pending;
    uint16_t peak, pad_gain;
    int32_t seed[2];                            /* decoder state before the first stored sample */
    int32_t predictor, sum;
} srec;
/* Entire take, then the 16 pads. The recorder has no audio-sized RAM allocation of its own. */
static sr_range_t sr_ranges[17] __attribute__((section(".ramx")));
static struct {
    volatile uint32_t remaining;                  /* output frames; published after the decoder state */
    uint32_t pos, end;
    int32_t pcm[2], level, step;
    uint16_t norm_q8;
    uint8_t factor, phase, fade_in;
} sr_preview __attribute__((section(".ramx")));
#define SR_MONITOR_FRAMES 512u
/* PCM lives past the FSMP bank in the paused mixer's delay line. */
#define SR_MONITOR_PCM (dly_buf + SMP_USER_SIZE / sizeof dly_buf[0])
_Static_assert(sizeof dly_buf >= SMP_USER_SIZE + 2u * SR_MONITOR_FRAMES * sizeof dly_buf[0],
               "delay RAM holds one FSMP bank and the monitor FIFO");
static volatile uint32_t sr_monitor_read, sr_monitor_write;
static uint8_t sr_monitor_primed;
static int sample_record_save(void);          /* sample_record_store.c, after storage */
static int sample_record_load(void);
static int sample_record_pad_load(void);
static int sample_record_pad_save(void);
static int sample_record_clear_bank(void);
static uint32_t sample_record_pad_space(void);
static uint32_t sample_record_pad_mask(void);

static int sample_record_pad_can_save(void)
{
    return srec.state == SR_TAKE && (srec.pad_dirty || sr_ranges[0].start || sr_ranges[0].end != srec.n);
}

static uint32_t sample_record_norm_gain(void)
{
    if (!srec.normalize)
        return 0;
    if (srec.pad_mode && srec.pad_gain)
        return srec.pad_gain;
    if (!srec.peak_known) {
        uint32_t pos = 0, peak = 0;
        sr_range_t cut = srec.pad_mode ? sr_ranges[0] : (sr_range_t){0, srec.n};
        int32_t pcm[2] = {srec.seed[0], srec.seed[1]};
        while (pos < cut.end) {
            adpcm_data_next(SR_DATA, &pos, pcm);
            uint32_t level = (uint32_t)(pcm[0] < 0 ? -pcm[0] : pcm[0]);
            if (pos > cut.start && level > peak)
                peak = level;
            if (!(pos & 4095u))
                fm1_wdt_feed();
        }
        srec.peak = (uint16_t)peak;
        srec.peak_known = 1;
    }
    return srec.peak ? (uint32_t)clamp((int32_t)((SR_NORM_PEAK << 8) / srec.peak), 1, SMP_NORM_MAX) : 256u;
}

static void sample_monitor_reset(void)
{
    sr_monitor_read = sr_monitor_write;
    sr_monitor_primed = 0;
}

/* The USB interrupt publishes complete stereo frames. The DAC owns the read position. */
static void sample_monitor_push(const int16_t *pcm, uint32_t n)
{
    uint32_t w = sr_monitor_write, space = SR_MONITOR_FRAMES - (w - sr_monitor_read);
    if (n > space)
        n = space;
    for (uint32_t i = 0; i < n; i++, w++) {
        uint32_t j = 2u * (w & (SR_MONITOR_FRAMES - 1u));
        SR_MONITOR_PCM[j] = pcm[2u * i];
        SR_MONITOR_PCM[j + 1u] = pcm[2u * i + 1u];
    }
    RING_PUBLISH();
    sr_monitor_write = w;
}

/* USB and I2S have independent clocks. Adjust consumption by a frame per half when the FIFO drifts. */
static __attribute__((noinline)) void sample_monitor_render(int32_t *out, int32_t gain)
{
    uint32_t r = sr_monitor_read, available = sr_monitor_write - r;
    if (!srec.usb_on || available < HALF_FRAMES + 2u || (!sr_monitor_primed && available < 2u * HALF_FRAMES)) {
        memset(out, 0, HALF_FRAMES * 2u * sizeof *out);
        if (!srec.usb_on)
            sample_monitor_reset();
        sr_monitor_primed = 0;
        return;
    }
    sr_monitor_primed = 1;
    uint32_t consume = available > 3u * HALF_FRAMES ? HALF_FRAMES + 1u :
                       available < 2u * HALF_FRAMES ? HALF_FRAMES - 1u : HALF_FRAMES;
    uint32_t step = (consume << 12) / HALF_FRAMES;
    for (uint32_t i = 0, phase = 0; i < HALF_FRAMES; i++, phase += step) {
        uint32_t p = 2u * ((r + (phase >> 12)) & (SR_MONITOR_FRAMES - 1u));
        uint32_t q = (p + 2u) & (2u * SR_MONITOR_FRAMES - 1u);
        int32_t frac = (int32_t)(phase & 4095u);
        for (uint32_t c = 0; c < 2u; c++) {
            int32_t a = SR_MONITOR_PCM[p + c], b = SR_MONITOR_PCM[q + c];
            int32_t sample = a + (((b - a) * frac) >> 12);
            out[2u * i + c] = (sample * gain) >> 12;
        }
    }
    RING_PUBLISH();
    sr_monitor_read = r + consume;
}

static void sample_preview_start(const sr_range_t *cut)
{
    uint32_t pos = 0;
    int32_t pcm[2] = {srec.seed[0], srec.seed[1]};
    if (cut->start >= cut->end || cut->end > srec.n)
        return;
    /* Seek in the main loop. The audio interrupt only decodes the samples it plays. */
    while (pos <= cut->start) {
        adpcm_data_next(SR_DATA, &pos, pcm);
        if (!(pos & 4095u)) fm1_wdt_feed();
    }
    sr_preview.pos = pos;
    sr_preview.end = cut->end;
    sr_preview.pcm[0] = pcm[0];
    sr_preview.pcm[1] = pcm[1];
    sr_preview.factor = SR_DECIMATION[srec.quality];
    sr_preview.phase = sr_preview.fade_in = 0;
    sr_preview.norm_q8 = (uint16_t)sample_record_norm_gain();
    RING_PUBLISH();
    sr_preview.remaining = (cut->end - cut->start) * sr_preview.factor;
}

/* Mono audition of the staged stream, at its recorded rate, with short fades at the cut.
 * The ordinary mixer cannot run while SR_DATA borrows its delay buffer. */
static void sample_preview_render(int32_t *out, uint32_t n, int32_t gain)
{
    uint32_t left = sr_preview.remaining, count = left < n ? left : n;
    for (uint32_t i = 0; i < count; i++, left--) {
        if (!sr_preview.phase) {
            int32_t sample = sr_preview.pcm[0];
            if (sr_preview.pos < sr_preview.end)
                adpcm_data_next(SR_DATA, &sr_preview.pos, sr_preview.pcm);
            sr_preview.level = sample * 256;
            sr_preview.step = (sr_preview.pcm[0] - sample) * 256 / sr_preview.factor;
            sr_preview.phase = sr_preview.factor;
        }
        int32_t fade = left - 1u < sr_preview.fade_in ? left - 1u : sr_preview.fade_in;
        int32_t x = (smp_normalize(sr_preview.level >> 8, sr_preview.norm_q8) * fade) >> 5;
        out[2u * i] = out[2u * i + 1u] = (x * gain) >> 12;
        sr_preview.level += sr_preview.step;
        sr_preview.phase--;
        if (sr_preview.fade_in < 32u)
            sr_preview.fade_in++;
    }
    if (count < n)
        memset(out + 2u * count, 0, (n - count) * 2u * sizeof *out);
    sr_preview.remaining = left;
}

static void sample_record_split(void)
{
    uint32_t start = sr_ranges[0].start, length = sr_ranges[0].end - start;
    srec.selected = 0;
    for (uint32_t i = 0; i < 16u; i++) {
        sr_ranges[i + 1u].start = start + length * i / 16u;
        sr_ranges[i + 1u].end = start + length * (i + 1u) / 16u;
    }
}

static void sample_record_stop(void)
{
    if (srec.state == SR_RECORD) {
        sr_ranges[0] = (sr_range_t){0, srec.n};
        if (srec.pad_mode && srec.n && !srec.fault)
            srec.pad_dirty = 1;
        RING_PUBLISH();
        srec.state = srec.fault ? SR_ERROR : srec.n ? SR_TAKE : SR_IDLE;
    }
}

static void sample_record_usb(uint32_t on)
{
    srec.usb_on = on != 0u;
    if (!on)
        sample_record_stop();
}

static void sample_record_bad_packet(void)
{
    if (srec.state == SR_RECORD) {
        srec.fault = 1;
        sample_record_stop();
    }
}

static void sample_record_start(void)
{
    srec.n = srec.meter = 0;
    srec.selected = 0;
    sr_ranges[16].end = 0;
    srec.fault = srec.confirm = srec.pair = srec.index = 0;
    srec.peak = 0;
    srec.pad_gain = 0;
    srec.seed[0] = srec.seed[1] = 0;
    srec.peak_known = 1;
    srec.normalize = sample_norm_pref;
    srec.predictor = srec.sum = 0;
    RING_PUBLISH();
    srec.state = SR_RECORD;
}

/* One mono sample, IMA ADPCM low nibble first, initial state 0/0
 * (eng_sample.c and tools/sampleio.py's format). Called only by the USB owner. */
static void sample_record_encode(int32_t pcm)
{
    uint32_t n = srec.n, code = 0;
    int32_t diff = pcm - srec.predictor, step = IMA_STEP[srec.index], delta = step >> 3;
    if (diff < 0) { code = 8; diff = -diff; }
    if (diff >= step) { code |= 4; diff -= step; delta += step; }
    if (diff >= (step >> 1)) { code |= 2; diff -= step >> 1; delta += step >> 1; }
    if (diff >= (step >> 2)) { code |= 1; delta += step >> 2; }
    srec.predictor = clamp(srec.predictor + (code & 8u ? -delta : delta), -32768, 32767);
    uint32_t level = (uint32_t)(srec.predictor < 0 ? -srec.predictor : srec.predictor);
    if (level > srec.peak)
        srec.peak = (uint16_t)level;
    srec.index = (uint8_t)clamp((int32_t)srec.index + IMA_IDX[code & 7u], 0, 88);
    if (n & 1u)
        SR_DATA[n >> 1] |= (uint8_t)(code << 4);
    else
        SR_DATA[n >> 1] = (uint8_t)code;
    srec.n = n + 1u;
    if (srec.n == srec.limit)
        sample_record_stop();
}

/* Stereo PCM frames from either USB input. This consumes the USB clock directly, without
 * the DAC's clock drift or a playback resampler. Pair state crosses packets. */
static __attribute__((noinline)) void sample_record_pcm(const int16_t *pcm, uint32_t frames)
{
    uint32_t i;
    if (!sample_modal || srec.state == SR_TAKE)
        return;
    sample_monitor_push(pcm, frames);
    if (srec.state != SR_RECORD) {
        for (i = 0; i < frames; i++) {
            int32_t mono = ((int32_t)pcm[2u * i] + pcm[2u * i + 1u]) / 2;
            uint32_t level = (uint32_t)(mono < 0 ? -mono : mono);
            if (level > srec.meter)
                srec.meter = level;
        }
        return;
    }
    for (i = 0; i < frames && srec.state == SR_RECORD; i++) {
        int32_t mono = ((int32_t)pcm[2u * i] + pcm[2u * i + 1u]) / 2;
        uint32_t level = (uint32_t)(mono < 0 ? -mono : mono);
        if (level > srec.meter)
            srec.meter = level;
        srec.sum += mono;
        if (++srec.pair == SR_DECIMATION[srec.quality]) {
            sample_record_encode(srec.sum / SR_DECIMATION[srec.quality]);
            srec.sum = 0;
            srec.pair = 0;
        }
    }
}
#endif
