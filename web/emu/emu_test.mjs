// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
// The browser build (build/emu/felucca.wasm, web/emu/felucca_web.c) in Node, as the worklet runs it. After X0X's
// tests/host/emu_test.mjs (charlesvestal/fm1-x0x, GPL-3.0).
//   node web/emu/emu_test.mjs build/emu/felucca.wasm [NATIVE.f32]
// Checks: it boots (splash, then HOME on the screen, the HOME LED; the power-on LED sweep under the splash, over by
// 1 s), a held key sounds and lights its LED, PLAY
// starts the sequencer (PLAY's green LED), a user preset saved from the USER page reaches the flash,
// and the flash sectors kept as the page keeps them bring it back in a fresh instance; the same gestures twice
// give the same audio (deterministic), with NATIVE.f32 (web/emu/native_check.c) the native build's, bit for bit.
// Then the cost: 1 s of a heavy song (FM6, PHYS, GRAIN chords, DRUM) against real time (BENCH_MAX, default 0.5:
// fails above half of real time on this machine).
import fs from "fs";
import { storeSectors, restoreSectors } from "./worklet.js";

const wasmPath = process.argv[2] || "build/emu/felucca.wasm", nativePath = process.argv[3];
const bytes = fs.readFileSync(wasmPath);
const B = { FX: 0, SEL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11, OCTDN: 12, OCTUP: 13 };
const EN = { SELECT: 0, ALGO: 1, PRESETS: 2, K1: 3, K2: 4, K3: 5, K4: 6 };
let fails = 0;
const check = (what, ok) => { console.log(`emu: ${what.padEnd(76)} ${ok ? "ok" : "FAIL"}`); if (!ok) fails++; };

async function device(saved) {
  const { instance } = await WebAssembly.instantiate(bytes, {});
  const ex = instance.exports, mem = ex.memory;
  ex._initialize();
  ex.web_nor_erase();
  if (saved) restoreSectors(new Uint8Array(mem.buffer, ex.web_nor(), ex.web_nor_size()), saved);
  ex.web_boot();
  const d = { ex, mem, peak: 0, sig: 0, rec: false, frames: 0, kept: [] };
  d.render = (ms) => {
    const n = Math.round(ms * 44.1);
    for (let k = 0; k < n; k += 128) {
      const m = Math.min(128, n - k);
      ex.web_render(m);
      const l = new Float32Array(mem.buffer, ex.web_out_l(), m), r = new Float32Array(mem.buffer, ex.web_out_r(), m);
      for (let i = 0; i < m; i++) {
        d.peak = Math.max(d.peak, Math.abs(l[i]), Math.abs(r[i]));
        if (d.rec) {
          d.sig = (d.sig * 31 + Math.round(l[i] * 32768) + 7 * Math.round(r[i] * 32768)) % 1000000007;
          d.kept.push(l[i], r[i]);
        }
      }
      d.frames += m;
    }
  };
  d.tap = (b) => { ex.web_buttons(1 << b); d.render(60); ex.web_buttons(0); d.render(60); };
  d.key = (k) => { ex.web_keys(1 << k); d.render(60); ex.web_keys(0); d.render(60); };
  d.turn = (role, n) => { for (let i = 0; i < Math.abs(n); i++) { ex.web_enc(role, Math.sign(n)); d.render(40); } };
  Object.defineProperty(d, "samples", { get: () => new Float32Array(d.kept) });
  d.screen = () => new Uint16Array(mem.buffer, ex.web_screen(), 240 * 240).slice();
  return d;
}
const colours = (fb) => new Set(fb).size;

// ---- boot, keys, screen, LEDs
const a = await device(null);
a.render(200);
const splash = colours(a.screen());
{ // the power-on LED sweep (hal/fm1_led_anim.h) under the splash: at 200 ms its head on the middle of the keyboard, the
  // keys it passed glowing (DIM HI), the ones ahead dark, the buttons not yet; the UI's LEDs untouched until it ends
  const p = a.ex.web_anim_levels(), lv = p ? Array.from(new Uint8Array(a.mem.buffer, p, 41)) : [];
  const keys = lv.slice(14), head = keys.indexOf(Math.max(...keys.map((q) => q & 127)) | 128);
  check(`power-on LED sweep: at 200 ms the head on key ${head}, glow behind, dark ahead, buttons dark`,
        lv.length === 41 && head >= 8 && head <= 18 && keys.slice(0, head - 6).every((q) => q === 128) &&
        keys.slice(head + 3).every((q) => q === 0) && lv.slice(0, 14).every((q) => q === 0) &&
        a.ex.web_lit_keys() === 0 && a.ex.web_lit_buttons() === 0);
}
a.render(800);
check("  over by 1 s (~0.70 s)", a.ex.web_anim_levels() === 0);
const home = a.screen();
check(`boots: the splash, then HOME (${colours(home)} colours), the HOME LED lit`,
      splash > 1 && colours(home) > 4 && (a.ex.web_lit_buttons() >> B.HOME & 1) === 1);
check("silent at rest", a.peak === 0);
{
  const d = await device(null);
  d.render(1000);
  const enterAudio = () => {
    d.ex.web_buttons(1 << B.HOME);
    d.render(850);
    d.ex.web_buttons(0);
    d.render(100);
  };
  const openSampler = () => {
    d.ex.web_buttons(1 << B.HOME);
    d.render(300);
    d.ex.web_buttons((1 << B.HOME) | (1 << B.OCTUP));
    d.render(60);
    d.ex.web_buttons(0);
    d.render(60);
  };
  enterAudio();
  d.turn(EN.ALGO, 2);                          // DISPLAY → CONTROL → AUDIO, USB AUDIO is the first row
  d.turn(EN.K1, 2);                            // BOTH → EXT > FM1 → FM1 > EXT
  const deferred = d.ex.web_test_usb_audio_mode() === 0;
  d.tap(B.HOME);
  const sendOnly = d.ex.web_test_usb_audio_mode() === 2;
  const restored = await device(storeSectors(new Uint8Array(d.mem.buffer, d.ex.web_nor(), d.ex.web_nor_size())));
  restored.render(1000);
  d.turn(EN.ALGO, 4);                           // SAMPLE track
  d.ex.web_input_on(1);
  openSampler();
  d.tap(B.REC);
  const blocked = d.ex.web_record_state() === 1;
  d.tap(B.HOME);
  enterAudio();                               // AUDIO tab and row are still selected
  d.turn(EN.K1, -1);
  d.tap(B.HOME);
  check("HOME > AUDIO selects USB direction, applies on exit and persists it",
        deferred && sendOnly && restored.ex.web_test_usb_audio_mode() === 2 && d.ex.web_test_usb_audio_mode() === 1);
  openSampler();
  d.tap(B.REC);
  new Int16Array(d.mem.buffer, d.ex.web_input_buf(), 256).fill(12000);
  d.ex.web_input_feed(128);
  check("the sampler records from EXT > FM1 and refuses recording in FM1 > EXT", blocked && d.ex.web_record_samples() > 0);

  d.tap(B.HOME);
  enterAudio();
  d.turn(EN.PRESETS, 1);                        // USB AUDIO → SAMPLE IN
  d.turn(EN.K1, 1);                             // EXT USB → USB MIC
  d.tap(B.HOME);
  openSampler();
  d.tap(B.REC);
  d.ex.web_input_feed(128);
  const micUnavailable = d.ex.web_record_state() === 1 && d.ex.web_record_samples() === 0;
  d.tap(B.HOME);
  enterAudio();
  d.turn(EN.K1, -1);                            // USB MIC → EXT USB
  d.tap(B.HOME);
  openSampler();
  d.tap(B.REC);
  d.ex.web_input_feed(128);
  check("SAMPLE IN switches sources and restores the same external USB profile",
        micUnavailable && d.ex.web_test_usb_audio_mode() === 1 && d.ex.web_record_samples() > 0);
}
{
  const d = await device(null);
  d.render(1000);
  const title = () => {
    const raw = new Uint8Array(d.mem.buffer, d.ex.web_test_page_title(), 24);
    return new TextDecoder().decode(raw.subarray(0, raw.indexOf(0)));
  };
  const pages = (button, n) => Array.from({ length: n }, () => { d.tap(button); return title(); });
  const save = pages(B.SAVE, 5);
  check("SAVE opens BANKS and cycles past the original project pages", save.join(",") === "BANKS,PRESETS,USER,PROJECT,BANKS");
  d.tap(B.HOME);
  const seq = pages(B.SEQ, 6);
  check("SEQ cycles NOTES, FEEL, PATTERN, AUTOMATION and the new SONG", seq.join(",") === "NOTES,FEEL,PATTERN,AUTOMATION,SONG,NOTES");

  check("can save a project with the old format's song and chain fields", d.ex.web_test_legacy_arrangement() === 0);
  const restored = await device(storeSectors(new Uint8Array(d.mem.buffer, d.ex.web_nor(), d.ex.web_nor_size())));
  restored.render(1000);
  check("loads the old project's stored arrangement data and active pattern", restored.ex.web_test_load_legacy_arrangement() === 1);
  restored.tap(B.PLAY);
  restored.render(2400);
  check("old SONG ONCE and CHAIN cannot advance or stop normal PLAY",
        restored.ex.web_playing() === 1 && restored.ex.web_test_active_entry() === 0);
  d.tap(B.SEQ);
  for (let k = 0; k < 3; k++) d.tap(B.SEQ);
  d.key(6);                                  // no bank 4 has been saved
  d.turn(EN.K1, 1);
  d.tap(B.PLAY);
  check("SONG with only empty slots keeps transport stopped", d.ex.web_playing() === 0);
  const migrationSaved = d.ex.web_test_song_old_settings() === 0;
  const migrated = await device(storeSectors(new Uint8Array(d.mem.buffer, d.ex.web_nor(), d.ex.web_nor_size())));
  migrated.render(1000);
  check("old queues migrate with the previous duration of each bank occurrence",
        migrationSaved && migrated.ex.web_test_song_queue() === 0x1221 &&
        [0, 1, 2, 3].map(migrated.ex.web_test_song_bars).join() === "1,8,8,1");
}
{
  const d = await device(null);
  const e = d.ex;
  d.render(1000);
  const clears = e.web_test_full_clears();
  e.web_test_song_fixture(0);
  d.tap(B.SAVE);
  d.turn(EN.K3, -2);                         // bank 1: one bar
  d.tap(B.OCTUP);
  const firstSaved = e.web_test_song_bank() === 0;
  const colourAt = (screen, x, y) => screen[y * 240 + x];
  const bankCard = (screen, bank) => [64, 80, 103, 118].map((y) => colourAt(screen, 7 + 59 * bank, y));
  const savedSelected = bankCard(d.screen(), 0);
  e.web_test_song_fixture(1);
  d.turn(EN.K1, 1);
  const emptySelected = bankCard(d.screen(), 1);
  const savedUnselected = bankCard(d.screen(), 0);
  check("BANKS uses the same solid selection for saved and empty cards",
        savedSelected.every((p, i) => p === savedSelected[0] && p === emptySelected[i] && p !== savedUnselected[i]));
  d.tap(B.OCTUP);
  const secondSaved = e.web_test_song_bank() === 1;
  d.tap(B.OCTUP);                            // confirm a replacement is needed
  d.tap(B.OCTDN);                            // cancel it
  d.turn(EN.K1, -1);
  d.tap(B.EDIT);
  const firstRestored = e.web_test_song_bank() === 0 && e.web_test_song_fixture_matches(0) === 1;
  d.turn(EN.K1, 1);
  d.tap(B.EDIT);
  check("BANKS saves and recalls two independent six-track patterns and mixes",
        firstSaved && secondSaved && firstRestored && e.web_test_song_fixture_matches(1) === 1);

  for (let k = 0; k < 5; k++) d.tap(B.SEQ);
  for (const k of [0, 2, 2, 4, 0]) d.key(k);
  const queueCell = (screen, pos) => [65, 76, 92, 98].map((y) => colourAt(screen, 6 + 29 * pos, y));
  const blankCursor = queueCell(d.screen(), 5);
  d.turn(EN.K2, -1);
  const filledCursor = queueCell(d.screen(), 4);
  const filledNormal = queueCell(d.screen(), 0);
  check("SONG highlights the entire selected cell, including occupied positions",
        filledCursor.every((p, i) => p === filledCursor[0] && p === blankCursor[i] && p !== filledNormal[i]));
  d.turn(EN.K2, -2);
  d.turn(EN.K3, -1);                         // set bank 2 to two bars from an occupied SONG cell
  d.turn(EN.K2, 3);
  d.turn(EN.SELECT, -2);
  d.tap(B.EDIT);
  check("SONG inserts repeated banks and removes the selected queue entry", e.web_test_song_queue() === 0x1221);
  d.turn(EN.K2, -2);
  d.turn(EN.K4, -1);
  d.tap(B.OCTUP);
  const movedRight = e.web_test_song_queue() === 0x1121;
  d.tap(B.EDIT);
  const deleted = e.web_test_song_queue() === 0x121;
  d.turn(EN.K2, 1);
  d.turn(EN.K4, 1);                           // append at the end, stay selected
  d.turn(EN.K4, 2);                           // change bank 1 to bank 3
  d.tap(B.OCTDN);
  check("K2 selects, K4 changes and appends, OCT changes order, EDIT deletes",
        movedRight && deleted && e.web_test_song_queue() === 0x1321);
  d.key(2);                                  // insert a second bank 2 before empty bank 3
  d.turn(EN.K2, -3);
  d.key(6);                                  // prepend empty bank 4
  check("queue retains empty bank positions for editing", e.web_test_song_queue() === 0x132214);
  d.turn(EN.K2, 4);
  d.turn(EN.K3, 1);                           // lengthen the last bank 1 only
  check("BANKS edits and SONG redraws avoid blanking the screen", e.web_test_full_clears() === clears);
  const lengths = () => [0, 1, 2, 3, 4, 5].map(e.web_test_song_bars).join();
  check("K3 edits one occurrence; moving and replacing an entry keeps its length", lengths() === "4,1,2,4,1,2");
  d.turn(EN.K1, 1);
  d.peak = 0;
  d.tap(B.PLAY);
  const started = e.web_test_song_position() === 2 && e.web_test_song_fixture_matches(0) === 1 && d.peak > 0.002;
  const until = (step) => { for (let i = 0; e.web_test_song_step() < step && i < 1600; i++) d.render(5); };
  until(15);
  const before = e.web_test_song_position() === 2;
  until(16);
  d.render(40);
  const changed = e.web_test_song_position() === 3 && e.web_test_song_fixture_matches(1) === 1;
  until(47);
  const twoBars = e.web_test_song_position() === 3;
  until(48);
  d.render(40);
  const repeated = e.web_test_song_position() === 4 && e.web_test_song_fixture_matches(1) === 1;
  until(111);
  const fourBars = e.web_test_song_position() === 4;
  until(112);
  d.render(40);
  const skipped = e.web_test_song_position() === 6 && e.web_test_song_fixture_matches(0) === 1;
  until(143);
  const lastTwoBars = e.web_test_song_position() === 6;
  until(144);
  d.render(40);
  check("SONG starts past empty banks, skips them mid-song, and loops on bar boundaries",
        started && before && changed && twoBars && repeated && fourBars && skipped && lastTwoBars &&
        e.web_test_song_position() === 2 && e.web_playing() === 1);
  d.turn(EN.K1, -1);
  until(162);
  check("SONG OFF immediately stops bank changes while ordinary PLAY continues",
        e.web_test_song_position() === 0 && e.web_playing() === 1 && e.web_test_song_fixture_matches(0) === 1);
  d.tap(B.PLAY);
  const sectors = storeSectors(new Uint8Array(d.mem.buffer, e.web_nor(), e.web_nor_size()));
  const restored = await device(sectors);
  restored.render(1000);
  check("SONG order and individual lengths survive a reboot and the mode starts OFF",
        restored.ex.web_test_song_queue() === 0x132214 && restored.ex.web_test_song_enabled() === 0 &&
        [0, 1, 2, 3, 4, 5].map(restored.ex.web_test_song_bars).join() === lengths());
  d.tap(B.SAVE);
  d.turn(EN.K1, 2);
  for (let revision = 0; revision < 13; revision++) {
    e.web_test_song_revise(revision);
    d.tap(B.OCTUP);
    if (revision) d.tap(B.OCTUP);
  }
  d.turn(EN.K1, -3);
  d.tap(B.EDIT);
  const bank1Survives = e.web_test_song_fixture_matches(0) === 1;
  d.turn(EN.K1, 3);
  d.tap(B.EDIT);
  check("repeated saves recycle unused patterns and retain the other banks",
        bank1Survives && e.web_test_song_bank() === 3 && e.web_test_song_revision(12) === 1);
}
a.ex.web_keys(1 << 7);                                        // C4
a.render(300);
const keyLit = (a.ex.web_lit_keys() >> 7) & 1;
a.ex.web_keys(0);
a.render(400);
check(`a key sounds (peak ${a.peak.toFixed(3)}) and lights its LED`, a.peak > 0.01 && keyLit === 1);
a.render(1500);
a.peak = 0;
a.ex.web_midi(0x90, 64, 100);                                  // Web MIDI: E4 on channel 1
a.render(300);
a.ex.web_midi(0x80, 64, 0);
a.render(300);
check(`a MIDI note in (USB-MIDI's queue) sounds (peak ${a.peak.toFixed(3)})`, a.peak > 0.01);
const draws = a.ex.web_screen_draws();
a.turn(EN.K1, 3);
check("KNOB 1 redraws the screen", a.ex.web_screen_draws() > draws);
a.tap(B.PLAY);
a.render(1000);
check("PLAY: the sequencer runs, PLAY's green LED", a.ex.web_playing() === 1 && (a.ex.web_lit_buttons() >> 14 & 1) === 1);
a.tap(B.PLAY);
a.render(300);
check("PLAY again stops it", a.ex.web_playing() === 0);
a.ex.web_buttons(1 << B.FX);                                  // #119: FX held, its map: the effects breathe
a.render(800);
const brK = a.ex.web_breath_keys(), brB = a.ex.web_breath_buttons(), litK = a.ex.web_lit_keys();
a.ex.web_buttons(0);
a.render(300);
check("FX held: its button and the effects' keys breathe, (2.0) its black keys 1..6 lit as GLO's (the tracks sound); " +
      "let go: nothing",                                         // (F#3 G#3 A#3 C#4 D#4 F#4: keys 1 3 5 8 10 13)
      (brB >> B.FX & 1) === 1 && brK !== 0 && (brK & litK) === 0 && litK === 0x252A &&
      a.ex.web_breath_keys() === 0 && a.ex.web_breath_buttons() === 0);
{ // the page's breathing peaks against the firmware's (hal/fm1_input.h FM1_LED_BREATH_PK / _LO, /256 of lit): the
  // colour at 50 % between the dark and the lit one by the LED's share, gamma-encoded (sRGB), within 0.06
  const html = fs.readFileSync(new URL("./index.html", import.meta.url), "utf8");
  const hal = fs.readFileSync(new URL("../../firmware/hal/fm1_input.h", import.meta.url), "utf8");
  const pk = (n) => +hal.match(new RegExp(`#define ${n} (\\d+)u`))[1] / 256;
  const srgb = (x) => x <= 0.0031308 ? 12.92 * x : 1.055 * x ** (1 / 2.4) - 0.055;
  const red = (c) => parseInt(c.slice(1, 3), 16);
  const share = (name, lit) => {                        // (the red channel: the peak's share of dark .. lit)
    const m = html.match(new RegExp(`@keyframes ${name} \\{ 0%, 100% \\{ fill: (#[0-9a-f]{6}); \\} 50% \\{ fill: (#[0-9a-f]{6})`));
    return (red(m[2]) - red(m[1])) / (lit - red(m[1]));
  };
  const hi = srgb(pk("FM1_LED_BREATH_PK")), lo = srgb(pk("FM1_LED_BREATH_PK_LO")), litBtn = 0xff, litSlit = 0xec;
  const got = [share("breath-btn", litBtn), share("breath-slit", litSlit), share("breath-btn-lo", litBtn), share("breath-slit-lo", litSlit)];
  check(`the page's breath peaks ${got.map((x) => x.toFixed(2)).join(" ")} ~ ${hi.toFixed(2)} (HI) ${lo.toFixed(2)} (LO)`,
        Math.abs(got[0] - hi) <= 0.06 && Math.abs(got[1] - hi) <= 0.06 && Math.abs(got[2] - lo) <= 0.06 &&
        Math.abs(got[3] - lo) <= 0.06);
}

// ---- a user preset saved from the panel, kept across a fresh instance
const w0 = a.ex.web_flash_writes_count();
for (let k = 0; k < 3; k++) a.tap(B.SAVE);
a.tap(B.OCTUP);
a.tap(B.OCTUP);
a.render(200);
const saved = storeSectors(new Uint8Array(a.mem.buffer, a.ex.web_nor(), a.ex.web_nor_size()));
check(`SAVE > USER: user preset 1 written (${Object.keys(saved).length} sectors kept)`,
      a.ex.web_test_user_preset(0) === 1 && a.ex.web_flash_writes_count() > w0 && Object.keys(saved).length > 0);
const kept = JSON.parse(JSON.stringify(Object.fromEntries(     // as the page keeps them (base64 in localStorage)
  Object.entries(saved).map(([k, v]) => [k, Buffer.from(v).toString("base64")]))));
const b = await device(Object.fromEntries(Object.entries(kept).map(([k, v]) => [k, new Uint8Array(Buffer.from(v, "base64"))])));
b.render(600);
const c = await device(null);
c.render(600);
check("a fresh instance with the kept sectors has it; one without does not",
      b.ex.web_test_user_preset(0) === 1 && c.ex.web_test_user_preset(0) === 0);

// ---- deterministic: the same gestures, the same samples
async function song() {
  const d = await device(null);
  d.render(500);
  d.ex.web_test_heavy();
  d.tap(B.PLAY);
  d.rec = true;
  d.render(2000);
  return d;
}
const s1 = await song(), s2 = await song();
check(`the heavy song plays (peak ${s1.peak.toFixed(3)}), twice the same samples`, s1.peak > 0.05 && s1.sig === s2.sig);
if (nativePath) {                                             // web/emu/native_check.c: the same song, built with cc
  const nat = new Float32Array(new Uint8Array(fs.readFileSync(nativePath)).buffer);
  const web = s1.samples;
  let diff = nat.length === web.length ? 0 : Infinity;
  for (let i = 0; i < web.length && diff === 0; i++) if (nat[i] !== web[i]) diff = i + 1;
  check(`the same song from the native build (cc): ${web.length / 2} frames, ${diff === 0 ? "bit for bit" : "differs at " + diff}`, diff === 0);
}

// ---- the cost: 1 s of the heavy song against real time (the best of 3, after 2 s to settle)
let best = Infinity;
s1.rec = false;
for (let i = 0; i < 3; i++) {
  const t0 = performance.now();
  s1.render(1000);
  best = Math.min(best, performance.now() - t0);
}
const ratio = best / 1000, max = +(process.env.BENCH_MAX || 0.5);
check(`1 s of the heavy song (FM6 PHYS GRAIN chords + DRUM) in ${best.toFixed(1)} ms: ${(ratio * 100).toFixed(1)} % of real time`, ratio < max);
console.log(fails ? `emu: ${fails} FAILED` : "emu: all ok");
process.exit(fails ? 1 : 0);
