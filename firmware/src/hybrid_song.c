/* SPDX-License-Identifier: GPL-3.0-only */
#if FELUCCA_SAMPLER
#define HY_BANKS 4u
#define HY_QUEUE 16u
static const char *const HY_LENGTH_LABEL[] = {"1B", "2B", "4B", "8B"};

typedef struct {
    uint8_t bank, bars;
} hy_song_entry_t;

static struct {
    uint8_t bank, cursor, enabled, length;
    hy_song_entry_t queue[HY_QUEUE];
    uint8_t default_bars[HY_BANKS];
    volatile uint8_t playing, landed;
    uint8_t next, playable;
} hy_song = {.default_bars = {2, 2, 2, 2}};

/* While SONG runs, launch_q and esnd hold the next bank's tracks. Flash and record decoding stay in the main loop.
 * The audio block commits the decoded tracks on the same bar boundary, irrespective of their individual divisions. */
static struct {
    int16_t g[G_COUNT];
    uint8_t set_g[G_COUNT];
    uint8_t lane_mute[NTRK];
    dx_lane_t dx[DV_NLANE];
    motion_store_t motion;
    uint32_t signature[NTRK];
    typeof(lists) entries;
    char name[PROJ_NAME_LEN + 1u];
} hy_stage;

static void hy_song_settings_read(const uint8_t *room)
{
    uint32_t i, version = room[2];
    if (room[0] != 'H' || room[1] != 'S' || (version != 1u && version != 2u) || room[3] > HY_QUEUE)
        return;
    for (i = 0; i < room[3]; i++)
        if (room[8u + i] >= (version == 1u ? HY_BANKS : 16u))
            return;
    for (i = 0; i < HY_BANKS; i++)
        hy_song.default_bars[i] = room[4u + i] < 4u ? room[4u + i] : 2u;
    hy_song.length = room[3];
    for (i = 0; i < hy_song.length; i++) {
        uint8_t entry = room[8u + i], bank = entry & 3u;
        /* V1 stored only the bank number. Keep the effective length of every old occurrence. */
        hy_song.queue[i] = (hy_song_entry_t){bank, version == 1u ? hy_song.default_bars[bank] : entry >> 2};
    }
}

static void hy_song_settings_write(uint8_t *room)
{
    room[0] = 'H';
    room[1] = 'S';
    room[2] = 2;
    room[3] = hy_song.length;
    memcpy(room + 4u, hy_song.default_bars, HY_BANKS);
    memset(room + 8u, 0, HY_QUEUE);
    for (uint32_t i = 0; i < hy_song.length; i++)
        room[8u + i] = (uint8_t)(hy_song.queue[i].bank | (hy_song.queue[i].bars << 2));
}

static int hy_song_stage(uint32_t pos)
{
    project_t *p = &proj_scratch;
    uint32_t slot = hy_song.queue[pos].bank, i, k;
    if (!proj_import(p, &proj_slot[slot], sizeof(project_store_t)))
        return 0;
    proj_bound(p);
    memset(&hy_stage.motion, 0, sizeof hy_stage.motion);
    memcpy(hy_stage.entries.ent, p->ent, sizeof p->ent);
    memcpy(hy_stage.entries.snd, p->snd, sizeof p->snd);
    memcpy(hy_stage.entries.cur, p->cur, sizeof p->cur);
    memcpy(hy_stage.entries.scene, p->scene, sizeof p->scene);
    memcpy(hy_stage.dx, p->dx_on ? p->dx : DX_KIT_DEF, sizeof hy_stage.dx);
    memcpy(hy_stage.lane_mute, p->lane_mute, sizeof hy_stage.lane_mute);
    proj_name_get(hy_stage.name, (const uint8_t *)p->name);
    for (i = 0; i < G_COUNT; i++) {
        hy_stage.set_g[i] = i != G_SLOT && i != G_LOAD && i != G_SAVE && !unit_g_id(i);
        hy_stage.g[i] = (int16_t)clamp(p->g[i], GP[i].min, GP[i].max);
    }
    for (k = 0; k < NTRK; k++) {
        launch_t *q = &launch_q[k];
        esnd_t *s = &esnd[k];
        const proj_trk_t *t = &p->t[k];
        uint32_t e = t->engine, n = p->ent[k][p->cur[k]][0];
        s->eng = t->engine;
        s->user = t->user && up_used(t->user - 1u) && up_engine(t->user - 1u) == e ? t->user : 0u;
        s->preset = ENGINES[e]->npresets && t->preset < PROJ_DEF_KEEP ? t->preset % ENGINES[e]->npresets : 0u;
        s->kit = 0;
        s->fm6 = 1;
        fm6_unpack(p->fm6[k], s->f6);
        for (i = 0; i < P_COUNT; i++)
            s->p[i] = (int16_t)param_fit(param_desc_of(e, i), t->p[i]);
        if (e == ENGI_FM6)
            s->p[P_E7] = (int16_t)fm6_match(s->f6, s->p[P_E7]);
        q->id = n && n <= NPAT ? (uint8_t)(n - 1u) : PAT_NONE;
        hy_stage.signature[k] = 0;
        if (q->id == PAT_NONE) {
            for (i = 0; i < NSTEP; i++)
                step_clear(&q->step[i]);
            continue;
        }
        if (pat_decode_for(k, e, q->id, q->step, q->time, &q->motion) ||
            hy_stage.motion.count + q->motion.count > MOTION_MAX)
            return 0;
        for (i = 0; i < 5u; i++)
            s->p[BK_TIME[i]] = q->time[i];
        memcpy(hy_stage.motion.event + hy_stage.motion.count, q->motion.event,
               q->motion.count * sizeof q->motion.event[0]);
        hy_stage.motion.count += q->motion.count;
        hy_stage.motion.on |= q->motion.on;
        if (bk_pack_raw(bk_rec, k, q->step, q->time, &q->motion, (q->motion.on >> k) & 1u))
            hy_stage.signature[k] = proj_hash(bk_rec, BK_REC);
    }
    hy_song.next = (uint8_t)pos;
    return 1;
}

static uint32_t hy_song_saved_banks(void)
{
    uint32_t mask = 0;
    for (uint32_t bank = 0; bank < HY_BANKS; bank++)
        if (proj_import(&proj_scratch, &proj_slot[bank], sizeof(project_store_t)))
            mask |= 1u << bank;
    return mask;
}

/* An empty or unreadable slot can still be in an edited or restored queue. Keep its place in the editor. */
static int hy_song_stage_next(uint32_t start)
{
    uint32_t pos = start;
    for (uint32_t i = 0; i < hy_song.length; i++) {
        uint32_t bank = 1u << hy_song.queue[pos].bank;
        if (hy_song.playable & bank) {
            if (hy_song_stage(pos))
                return 1;
            hy_song.playable &= (uint8_t)~bank;
        }
        pos = (pos + 1u) % hy_song.length;
    }
    return 0;
}

static __attribute__((noinline)) void hy_song_apply(void)
{
    uint32_t k, i;
    for (i = 0; i < G_COUNT; i++)
        if (hy_stage.set_g[i])
            song.g[i] = hy_stage.g[i];
    motion = hy_stage.motion;
    memset(motion_active, 0, sizeof motion_active);
    motion_base_valid = (1u << NTRK) - 1u;
    for (k = 0; k < NTRK; k++) {
        track_t *t = &trk[k];
        seq_release(t);
        arp_forget(t);
        t->nheld = 0;
        memcpy(t->p, esnd[k].p, sizeof t->p);
        esnd_put(t, &esnd[k]);
        fm6_slot[k] = (uint8_t)t->p[P_E7];
        memcpy(t->step, launch_q[k].step, sizeof t->step);
        drum_mute[k] = hy_stage.lane_mute[k];
        mute_arm[k] = 0;
        t->seq_idx = (uint16_t)(t->p[P_SLEN] - 1);
        t->seq_pos = 0x7FFFFFFFu;
        t->seq_cnt = t->nud = t->rskip_n = t->rh_n = t->rat_left = 0;
        sq[k].alt = 0;
    }
    memcpy(dx_kit, hy_stage.dx, sizeof dx_kit);
    hy_song.playing = hy_song.next;
    hy_song_ready = 0;
    hy_song.landed = 1;
}

static void hy_song_publish(void)
{
    uint32_t k;
    hy_song.landed = 0;
    lists = hy_stage.entries;
    for (k = 0; k < NTRK; k++) {
        trk_pid[k] = launch_q[k].id == PAT_NONE ? 0 : launch_q[k].id + 1u;
        trk_sig[k] = hy_stage.signature[k];
        mom_drop(&trk[k]);
    }
    motion_lost = 0;
    scene_forget();
    undo_clear();
    str_cpy(proj_name, hy_stage.name, sizeof proj_name);
    proj_cur = hy_song.queue[hy_song.playing].bank;
    sync_reload = 1;
    ui.force = 1;
}

static void hy_song_cancel(void)
{
    uint32_t f = irq_save();
    hy_song_running = hy_song_ready = 0;
    irq_restore(f);
    if (hy_song.landed)
        hy_song_publish();
    ui.force = 1;
}

static int hy_song_play(void)
{
    uint32_t f;
    if (hy_song_running && (song.playing || seq_counting() || transport_req == 1u)) {
        hy_song_cancel();
        transport_req = 2;
        return 1;
    }
    if (!hy_song.enabled || song.playing || seq_counting() || transport_req)
        return 0;
    if (ui.menu || ui.confirm || name_on())
        return 1;
    if (!hy_song.length) {
        ui_message("ADD BANKS TO SONG");
        return 1;
    }
    (void)stage_cancel();
    hy_song.playable = (uint8_t)hy_song_saved_banks();
    if (!hy_song_stage_next(0)) {
        ui_message("SAVE A BANK FIRST");
        return 1;
    }
    f = irq_save();
    launch_drop();
    song.rec = 0;
    hy_song_running = 1;
    hy_song_deadline = 0;
    hy_song_apply();
    irq_restore(f);
    hy_song_publish();
    transport_req = 1;
    return 1;
}

static void hy_song_poll(void)
{
    uint32_t next, at, f;
    if (!hy_song_running)
        return;
    if (!song.playing && !seq_counting() && transport_req != 1u) {
        hy_song_cancel();
        return;
    }
    if (hy_song_ready)
        return;
    if (hy_song.landed)
        hy_song_publish();
    at = hy_song_deadline + (16u << hy_song.queue[hy_song.playing].bars);
    next = (hy_song.playing + 1u) % hy_song.length;
    if (!hy_song_stage_next(next)) {
        hy_song_cancel();
        transport_req = 2;
        ui_message("COULD NOT LOAD SONG BANK");
        return;
    }
    f = irq_save();
    hy_song_deadline = at;
    RING_PUBLISH();
    hy_song_ready = 1;
    irq_restore(f);
}

static void hy_song_replace(uint32_t slot)
{
    (void)project_save(slot);
    ui.force = 1;
}

static void hy_song_add(uint32_t bank, int advance)
{
    uint32_t i, pos = hy_song.cursor;
    if (hy_song.length == HY_QUEUE) {
        ui_message("SONG QUEUE FULL");
        return;
    }
    for (i = hy_song.length; i > pos; i--)
        hy_song.queue[i] = hy_song.queue[i - 1u];
    hy_song.queue[pos] = (hy_song_entry_t){(uint8_t)bank, hy_song.default_bars[bank]};
    hy_song.length++;
    if (advance && hy_song.cursor + 1u < HY_QUEUE)
        hy_song.cursor++;
    settings_save();
}

static void hy_song_remove(void)
{
    uint32_t pos = hy_song.cursor;
    if (pos >= hy_song.length)
        return;
    hy_song.length--;
    for (uint32_t i = pos; i < hy_song.length; i++)
        hy_song.queue[i] = hy_song.queue[i + 1u];
    settings_save();
}

static void hy_song_move(int dir)
{
    int32_t pos = hy_song.cursor, dest = pos + dir;
    if (pos >= hy_song.length || dest < 0 || dest >= hy_song.length)
        return;
    hy_song_entry_t entry = hy_song.queue[pos];
    hy_song.queue[pos] = hy_song.queue[dest];
    hy_song.queue[dest] = entry;
    hy_song.cursor = (uint8_t)dest;
    settings_save();
}

static int hy_song_page(void)
{
    uint32_t g = cur_page()->graph;
    return !ui.home && (g == GR_HY_BANKS || g == GR_HY_SONG);
}

static int hy_song_input(uint32_t pressed, uint32_t notes)
{
    uint32_t graph = cur_page()->graph, i, bank = hy_song.bank;
    uint8_t *length = 0;
    int32_t k1, k2, k3, k4, select;
    if (!hy_song_page())
        return 0;
    song.grid = 2;                                     /* the white keys here edit the queue */
    k1 = panel_enc(EN_K1);
    k2 = panel_enc(EN_K2);
    k3 = panel_enc(EN_K3);
    k4 = panel_enc(EN_K4);
    select = panel_enc(EN_SELECT);
    if (graph == GR_HY_BANKS) {
        if (k1 || select)
            hy_song.bank = (uint8_t)clamp((int32_t)bank + k1 + select, 0, HY_BANKS - 1u);
        bank = hy_song.bank;
        length = &hy_song.default_bars[bank];
        if ((pressed >> panel.btn[B_OCTUP]) & 1u) {
            if (transport_busy())
                ui_message("STOP TO SAVE");
            else if (project_used(bank))
                confirm_open(CF_HY_BANK, bank);
            else
                hy_song_replace(bank);
        }
        if ((pressed >> panel.btn[B_EDIT]) & 1u) {
            if (transport_busy())
                ui_message("STOP TO LOAD");
            else
                project_load(bank);
        }
    } else {
        if (k1 < 0) {
            hy_song.enabled = 0;
            hy_song_cancel();
        } else if (k1 > 0) {
            if (transport_busy() && !hy_song.enabled)
                ui_message("STOP TO ENABLE SONG");
            else
                hy_song.enabled = 1;
        }
        if (k2 || select) {
            uint32_t last = hy_song.length < HY_QUEUE ? hy_song.length : HY_QUEUE - 1u;
            hy_song.cursor = (uint8_t)clamp((int32_t)hy_song.cursor + k2 + select, 0, last);
        }
        if (!transport_busy()) {
            if (k4) {
                if (hy_song.cursor == hy_song.length) {
                    hy_song_add(k4 > 0 ? 0u : HY_BANKS - 1u, 0);
                } else {
                    uint8_t *entry = &hy_song.queue[hy_song.cursor].bank;
                    uint32_t chosen = (uint32_t)clamp((int32_t)*entry + k4, 0, HY_BANKS - 1u);
                    if (chosen != *entry) {
                        *entry = (uint8_t)chosen;
                        settings_save();
                    }
                }
            }
            for (i = 0; i < HY_BANKS; i++)
                if (notes & (1u << SMP_PAD_KEYS[i]))
                    hy_song_add(i, 1);
            if ((pressed >> panel.btn[B_EDIT]) & 1u)
                hy_song_remove();
            if ((pressed >> panel.btn[B_OCTDN]) & 1u)
                hy_song_move(-1);
            else if ((pressed >> panel.btn[B_OCTUP]) & 1u)
                hy_song_move(1);
        }
        if (hy_song.cursor < hy_song.length)
            length = &hy_song.queue[hy_song.cursor].bars;
    }
    if (k3 && length && !transport_busy()) {
        uint8_t bars = (uint8_t)clamp((int32_t)*length + k3, 0, 3);
        if (bars != *length) {
            *length = bars;
            settings_save();
        }
    }
    if ((pressed >> panel.btn[B_PLAY]) & 1u)
        play_press();
    if (pressed || notes || k1 || k2 || k3 || k4 || select)
        ui.force = 1;
    return 1;
}

static int hy_song_draw(void)
{
    uint32_t graph = cur_page()->graph, i;
    char b[32];
    if (!hy_song_page())
        return 0;
    if (ui.force) {
        const uint32_t split = 144;
        cv_begin(240, split - H_HEAD, T_BG);
        cv_oy = -H_HEAD;
        if (graph == GR_HY_BANKS) {
            cv_text_in(0, 30, 240, &AF_M, "BANKS", T_THEME, T_BG);
            for (i = 0; i < HY_BANKS; i++) {
                uint32_t x = 5u + 59u * i;
                int picked = i == hy_song.bank;
                uint16_t fg = picked ? T_BG : T_TEXT;
                uint16_t bg = picked ? T_TEXT : T_SURF;
                const char *status = project_used(i) ? "SAVED" : "EMPTY";
                cv_rect(x, 62, 53, 63, bg);
                b[0] = (char)('1' + i);
                b[1] = 0;
                cv_text_in(x, 68, 53, &AF_M, b, fg, bg);
                cv_text_in(x, 98, 53, &AF_S, status, fg, bg);
            }
            cv_oy = 0;
            cv_blit(0, H_HEAD);
            cv_begin(240, 240 - split, T_BG);
            cv_oy = -(int32_t)split;
            cv_text_in(0, 145, 240, &AF_S, "K1 BANK   K3 DEFAULT BARS", T_TEXT, T_BG);
            str_cpy(b, "BANK 1 DEFAULT ", sizeof b);
            b[5] = (char)('1' + hy_song.bank);
            str_cpy(b + 15, HY_LENGTH_LABEL[hy_song.default_bars[hy_song.bank]], sizeof b - 15u);
            cv_text_in(0, 164, 240, &AF_S, b, T_THEME, T_BG);
            cv_text_in(0, 205, 240, &AF_S, "OCT+ SAVE   EDIT LOAD", T_TEXT, T_BG);
        } else {
            uint32_t saved = hy_song_running ? hy_song.playable : hy_song_saved_banks();
            int missing = 0, usable = 0;
            cv_text_in(0, 30, 240, &AF_M, hy_song.enabled ? "SONG ON" : "SONG OFF", T_THEME, T_BG);
            for (i = 0; i < HY_QUEUE; i++) {
                uint32_t x = 5u + 29u * (i % 8u), y = 65u + 42u * (i / 8u);
                int active = hy_song_running && i == hy_song.playing;
                int picked = i == hy_song.cursor;
                int absent = i < hy_song.length && !(saved & (1u << hy_song.queue[i].bank));
                uint16_t fg = active || picked ? T_BG : absent ? T_ACCENT : T_TEXT;
                uint16_t bg = picked ? T_TEXT : active ? T_THEME : T_SURF;
                cv_rect(x, y, 26, 35, bg);
                b[0] = i < hy_song.length ? (char)('1' + hy_song.queue[i].bank) : '-';
                b[1] = 0;
                cv_text_in(x, y + 1u, 26, &AF_M, b, fg, bg);
                if (i < hy_song.length) {
                    const char *label = absent ? "SKIP" : HY_LENGTH_LABEL[hy_song.queue[i].bars];
                    cv_text_in(x, y + 17u, 26, &AF_S, label, fg, bg);
                    missing |= absent;
                    usable |= !absent;
                }
                if (active && picked)
                    cv_rect(x + 2u, y + 32u, 22, 2, T_THEME);
            }
            cv_oy = 0;
            cv_blit(0, H_HEAD);
            cv_begin(240, 240 - split, T_BG);
            cv_oy = -(int32_t)split;
            cv_text_in(0, 146, 240, &AF_S, !hy_song.length ? "ADD BANKS TO START" : !usable ? "SAVE A BANK IN BANKS FIRST" :
                       missing ? "PLAY SKIPS UNAVAILABLE BANKS" : "WHITE KEYS 1-4: INSERT", missing ? T_ACCENT : T_MID, T_BG);
            cv_text_in(0, 168, 240, &AF_S, "K2 CURSOR   K4 BANK   EDIT DELETE", T_TEXT, T_BG);
            cv_text_in(0, 189, 240, &AF_S, "K3 THIS CELL: 1/2/4/8 BARS", T_TEXT, T_BG);
            cv_text_in(0, 210, 240, &AF_S, "K1 ON/OFF   PLAY START/STOP", T_MID, T_BG);
        }
        cv_oy = 0;
        cv_blit(0, split);
    }
    draw_head();
    ui.force = 0;
    if (ui.msg_t && !--ui.msg_t)
        ui.force = 1;
    return 1;
}
#endif
