// SPDX-License-Identifier: GPL-3.0-only
// Exercise the physical panel's C recorder, not the former JS bank uploader.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { crc32, encodeSlot, MAX_SAMPLES } from './sampler.js';
import { storeSectors, restoreSectors } from './worklet.js';
const bytes = fs.readFileSync('build/emu/felucca.wasm');
const FX = 0, SEL = 1, REC = 11, SAVE = 7, HOME = 6, SEQ = 9, EDIT = 4, PLAY = 10, OCTDN = 12, OCTUP = 13;
const TRIM_MASK = (1 << 18) - 1;
async function device(saved) {
  const { instance } = await WebAssembly.instantiate(bytes, {}), ex = instance.exports;
  ex._initialize(); ex.web_nor_erase();
  const nor = () => new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size());
  if (saved) restoreSectors(nor(), saved);
  ex.web_boot();
  function render(ms, output) {
    for (let n = Math.ceil(ms * 44.1); n > 0; n -= 128) {
      const frames = Math.min(n, 128);
      ex.web_render(frames);
      if (output)
        output.push(...new Float32Array(ex.memory.buffer, ex.web_out_l(), frames));
    }
  }
  render(1000);
  const tap = (button) => { ex.web_buttons(1 << button); render(60); ex.web_buttons(0); render(60); };
  const turn = (role, steps) => { for (let i = 0; i < Math.abs(steps); i++) { ex.web_enc(role, Math.sign(steps)); render(60); } };
  const feed = (pcm, chunks = [44, 45]) => {
    for (let frame = 0, j = 0; frame < pcm.length / 2; j++) {
      const n = Math.min(chunks[j % chunks.length], pcm.length / 2 - frame);
      new Int16Array(ex.memory.buffer, ex.web_input_buf(), n * 2).set(pcm.subarray(frame * 2, (frame + n) * 2));
      ex.web_input_feed(n); frame += n;
    }
  };
  const open = (octave = OCTUP) => {
    ex.web_buttons(1 << HOME); render(300);
    ex.web_buttons((1 << HOME) | (1 << octave)); render(60);
    ex.web_buttons(0); render(60);
  };
  const key = (k) => { ex.web_keys(1 << k); render(60); ex.web_keys(0); render(60); };
  return { ex, nor, render, tap, turn, feed, open, key };
}
const pcm = Int16Array.from({ length: 44100 * 2 }, (_, i) => Math.round(Math.sin(Math.floor(i / 2) * 2 * Math.PI * 220 / 44100) * 18000));
const mono = Float32Array.from({ length: 22050 }, (_, i) => Math.trunc((pcm[4 * i] + pcm[4 * i + 2]) / 2) / 32768);
const expected = encodeSlot(mono, 'USB TAKE');
const peakOf = (samples) => samples.reduce((peak, value) => Math.max(peak, Math.abs(value)), 0);
{
  const recorded = [];
  for (const level of [0.1, 1.7]) {
    const n = await device();
    n.turn(1, 4); n.open(); n.ex.web_input_on(1);
    n.tap(REC); n.feed(pcm.map((x) => Math.round(x * level))); n.tap(REC);
    const audition = () => {
      const audio = [];
      n.tap(PLAY); n.render(150, audio); n.tap(PLAY);
      return peakOf(audio);
    };
    const normalized = audition();
    n.tap(FX);
    const raw = audition();
    if (level < 1) assert(normalized > 6 * raw, 'normalization amplifies a quiet take');
    else assert(normalized < 0.86 * raw, 'normalization attenuates a loud take');
    n.tap(FX); n.tap(SAVE); n.render(2200);
    const restored = await device(storeSectors(n.nor()));
    restored.ex.web_midi(0x94, 60, 110);
    const playback = [];
    restored.render(300, playback);
    recorded.push([normalized, peakOf(playback)]);
    restored.open(OCTDN);
    assert.equal(restored.ex.web_record_state(), 3, 'a normalized take still opens in the trim editor');
  }
  assert(recorded[0][1] > 0.01 && recorded[1][1] > 0.01, 'normalized recordings play after reboot');
  assert(recorded[0].every((v, i) => Math.abs(v / recorded[1][i] - 1) < 0.06), 'quiet and loud takes reach the same level in preview and on keys');
  const p = await device();
  p.turn(1, 4); p.open(); p.turn(6, -1); p.tap(HOME); p.render(500);
  const p2 = await device(storeSectors(p.nor()));
  p2.turn(1, 4); p2.open(); p2.ex.web_input_on(1);
  p2.tap(REC); p2.feed(pcm); p2.tap(REC); p2.tap(SAVE);
  const rawHeader = new DataView(p2.nor().buffer, p2.nor().byteOffset + 0xa0000, 512);
  assert.equal(rawHeader.getUint32(28, true), 22050, 'K4 NORM OFF is remembered for new takes across a reboot');
}
{
  const m = await device(); m.turn(1, 4); m.open(); m.ex.web_input_on(1);
  const clears = m.ex.web_test_full_clears();
  const stream = () => {
    for (let i = 0; i < 32; i++) {
      const input = new Int16Array(m.ex.memory.buffer, m.ex.web_input_buf(), 256);
      for (let s = 0; s < 256; s += 2) { input[s] = 12000; input[s + 1] = -8000; }
      m.ex.web_input_feed(128);
      m.ex.web_render(128);
    }
    return [m.ex.web_out_l(), m.ex.web_out_r()].map((ptr) => new Float32Array(m.ex.memory.buffer, ptr, 128)[0]);
  };
  const idle = stream();
  assert(idle[0] > .01 && idle[1] < -.01 && m.ex.web_record_samples() === 0, 'USB is monitored in stereo before REC');
  m.tap(REC);
  const recording = stream();
  assert(recording[0] > .01 && recording[1] < -.01 && m.ex.web_record_samples() === 2048, 'monitoring and capture run together');
  m.tap(REC); assert.equal(m.ex.web_record_state(), 3);
  m.turn(5, 1);
  const stopped = stream();
  assert.deepEqual(stopped, [0, 0], 'the live monitor yields to trim preview');
  assert.equal(m.ex.web_test_full_clears(), clears, 'recording, transition to trim, and trim edits never blank the screen');
}
const a = await device(); a.turn(1, 4); assert.equal(a.ex.web_selected_track(), 4);
a.open(); assert.equal(a.ex.web_record_state(), 1, 'HOME + OCT+ opens on-device USB SAMPLE');
const old = a.nor().slice();
a.ex.web_input_on(1); a.tap(REC); assert.equal(a.ex.web_record_state(), 2);
a.feed(pcm); assert.equal(a.ex.web_record_samples(), 22050);
a.render(3000); assert.deepEqual(a.nor(), old, 'capture never erases flash or saves unrelated objects');
a.tap(REC); assert.equal(a.ex.web_record_state(), 3);
a.tap(SAVE); assert.equal(a.ex.web_record_state(), 0); assert.equal(a.ex.web_sample_count(0), 1);
const after = a.nor().slice();
assert.deepEqual(after.subarray(0, 0xa0000), old.subarray(0, 0xa0000));
assert.deepEqual(after.subarray(0xb4000), old.subarray(0xb4000), 'writes stay inside USR1');
const h = new DataView(after.buffer, 0xa0000, 512);
assert.equal(h.getUint32(36, true), 22050); // full zone end
assert.equal(h.getUint32(48, true), 32768); // 22.05 kHz
assert.deepEqual(after.subarray(0xa0000 + 512, 0xa0000 + expected.length), expected.subarray(512), 'firmware capture matches FSMP encoder byte for byte across odd packets');
a.render(2000);
const b = await device(storeSectors(a.nor())); assert.equal(b.ex.web_sample_count(0), 1);
b.ex.web_midi(0x94, 60, 110); b.ex.web_render(1024);
assert(new Float32Array(b.ex.memory.buffer, b.ex.web_out_l(), 1024).some((v) => Math.abs(v) > .01), 'recorded sample plays after reboot');

// Cancellation and overwrite confirmation preserve the previous committed take.
a.open(); a.tap(REC); a.feed(pcm.subarray(0, 4000)); a.tap(REC);
const committed = a.nor().slice();
a.tap(SAVE); assert.equal(a.ex.web_record_state(), 3, 'first SAVE only asks before overwrite');
assert.deepEqual(a.nor(), committed);
a.tap(HOME); assert.equal(a.ex.web_record_state(), 0); assert.deepEqual(a.nor(), committed, 'HOME discards without any flash writes');

// Two sample tracks / separate banks, stopped limit, disconnect and error paths.
a.open(); a.turn(3, 1); a.tap(REC); a.feed(pcm); a.ex.web_input_on(0);
assert.equal(a.ex.web_record_state(), 3, 'USB disconnect stops and retains a partial take');
a.tap(SAVE); assert.equal(a.ex.web_sample_count(1), 1); assert.equal(a.ex.web_sample_count(0), 1);
a.ex.web_input_on(1); a.open(); a.tap(REC);
const enough = new Int16Array((MAX_SAMPLES * 2 + 100) * 2);
a.feed(enough, [1024]); assert.equal(a.ex.web_record_state(), 3); assert.equal(a.ex.web_record_samples(), MAX_SAMPLES);
a.tap(HOME);
a.open(); a.tap(REC); a.feed(pcm.subarray(0, 4000)); a.ex.web_record_fault();
assert.equal(a.ex.web_record_state(), 4); const faultBefore = a.nor().slice(); a.tap(SAVE);
assert.deepEqual(a.nor(), faultBefore, 'USB errors cannot commit a damaged take'); a.tap(HOME);
a.open(); a.turn(3, 1); a.tap(REC); a.feed(pcm); a.tap(REC);
a.ex.web_test_flash_fail(21); a.tap(SAVE); assert.equal(a.ex.web_record_state(), 4);
assert.equal(a.ex.web_sample_count(2), 0, 'failed payload write leaves header unpublished');
a.ex.web_test_flash_fail(-1); a.tap(HOME);
{
  const c = await device(storeSectors(a.nor()));
  c.turn(1, 4 - c.ex.web_selected_track());
  c.open(); c.ex.web_input_on(1); c.turn(3, -2); c.turn(5, 2);
  assert.equal(c.ex.web_sample_count(0), 1);
  assert.equal(c.ex.web_sample_count(1), 1);
  const before = c.nor().slice();
  c.tap(REC);
  assert.equal(c.ex.web_record_state(), 1, 'a Whole take blocks Pad Takes before clearing');
  const clear = () => {
    c.ex.web_buttons(1 << OCTDN); c.render(60);
    c.ex.web_buttons((1 << OCTDN) | (1 << OCTUP)); c.render(60);
    c.ex.web_buttons(0); c.render(60);
  };
  const screen = () => new Uint16Array(c.ex.memory.buffer, c.ex.web_screen(), 240 * 240).slice();
  const hasClearHint = () => new Set(screen().subarray(149 * 240 + 35, 149 * 240 + 205)).size > 1;
  const sampler = screen();
  assert(hasClearHint(), 'the record screen shows the clear shortcut on an occupied bank');
  clear();
  const prompt = screen();
  assert.notDeepEqual(prompt, sampler, 'the two octave buttons open the clear confirmation');
  c.turn(3, 2);
  assert.deepEqual(screen(), prompt, 'the selected USR is frozen during confirmation');
  assert.deepEqual(c.nor(), before, 'the shortcut itself does not write flash');
  c.tap(EDIT);
  assert.deepEqual(screen(), sampler, 'EDIT cancels back to the sampler');
  assert.deepEqual(c.nor(), before);
  clear();
  c.ex.web_test_flash_fail(0); c.tap(SAVE);
  assert.deepEqual(c.nor(), before, 'a failed first sector erase preserves the bank');
  assert.notDeepEqual(screen(), prompt, 'a failed erase offers retry');
  c.ex.web_test_flash_fail(-1); c.tap(SAVE);
  assert.equal(c.ex.web_sample_count(0), 0);
  assert(!hasClearHint(), 'an empty bank drops the clear shortcut');
  assert.deepEqual(c.nor().subarray(0, 0xa0000), before.subarray(0, 0xa0000));
  assert(c.nor().subarray(0xa0000, 0xb4000).every((byte) => byte === 255), 'the selected USR was erased in full');
  assert.deepEqual(c.nor().subarray(0xb4000), before.subarray(0xb4000), 'other banks and flash data are untouched');
  c.tap(REC);
  c.feed(enough, [1024]);
  assert.equal(c.ex.web_record_samples(), MAX_SAMPLES, 'Pad Takes can use the full capacity of the cleared USR');
  c.tap(SAVE);
  assert.equal(c.nor()[0xa0007], 0xb2, 'the same USR now holds an independent pad bank');
}

// Low rate, independent pad edges, and whole trim persist without touching the source stream.
const d = await device(); d.turn(1, 4); d.open(); d.turn(4, 2); d.turn(5, 1);
const withSilence = pcm.slice(); withSilence.fill(0, 0, 4410);
d.ex.web_input_on(1); d.tap(REC); d.feed(withSilence); d.tap(REC);
assert.equal(d.ex.web_record_samples(), 7350);
d.turn(5, 5); d.turn(6, -6); // trim the whole take
d.key(2); d.turn(5, 2); d.turn(6, -3); // second white key, both boundaries
d.tap(SAVE); assert.equal(d.ex.web_sample_count(0), 16);
const chops = new DataView(d.nor().buffer, d.nor().byteOffset + 0xa0000, 512);
assert.equal(chops.getUint32(24, true), 70);
assert.equal(chops.getUint32(28, true) & TRIM_MASK, 7266);
assert.equal(chops.getUint32(40, true), 70);
assert.equal(chops.getUint32(68, true), Math.floor(7350 / 16) + 28);
assert.equal(chops.getUint32(64, true), Math.floor(7350 * 2 / 16) - 42);
assert.equal(chops.getUint8(32 + 28 + 25), 55); // G3, second white key
assert.equal(chops.getUint8(32 + 15 * 28 + 25), 79); // G5, last white key
d.render(2200);

const e = await device(storeSectors(d.nor())); e.open(OCTDN);
assert.equal(e.ex.web_record_state(), 3, 'HOME + OCT- opens the saved bank directly after reboot');
assert.equal(e.ex.web_record_samples(), 7350, 'uncut length retained');
const screen = new Uint16Array(e.ex.memory.buffer, e.ex.web_screen(), 240 * 240);
const pixel = (x, y) => screen[y * 240 + x];
assert.equal(pixel(20, 101), pixel(20, 118), 'leading silence is flat');
assert.notEqual(pixel(115, 101), pixel(115, 118), 'waveform shows the recorded sound');
assert.equal(pixel(14, 88), pixel(14, 118), 'START draws a vertical marker');
assert.notEqual(pixel(14, 88), pixel(20, 88), 'START stands out from the waveform background');
// PLAY auditions the in-RAM trim. It must not run the transport or write flash.
const beforePreview = e.ex.web_flash_writes_count();
e.tap(PLAY);
const wholeAudio = [];
e.render(25, wholeAudio);
assert(wholeAudio.some((x) => Math.abs(x) > .02), 'PLAY auditions the whole take');
assert.equal(e.ex.web_playing(), 0, 'preview does not start the sequencer');
e.tap(PLAY);
const stopped = [];
e.render(25, stopped);
assert(stopped.every((x) => x === 0), 'PLAY stops an active preview');

e.key(2); e.turn(5, -1);
const cutAudio = [];
e.ex.web_keys(1 << 2); e.render(110, cutAudio); e.ex.web_keys(0); e.render(20);
const first = cutAudio.findIndex((x) => Math.abs(x) > .001);
const last = cutAudio.findLastIndex((x) => Math.abs(x) > .001);
const cutFrames = (chops.getUint32(64, true) - chops.getUint32(68, true) + 14) * 6;
assert(first >= 0 && Math.abs(last - first + 1 - cutFrames) < 70, 'pressing the selected white key auditions its latest unsaved bounds');
assert(cutAudio.slice(last + 80).every((x) => x === 0), 'preview ends at the cut');
const noPad = [];
e.ex.web_keys(1 << 1); e.render(80, noPad); e.ex.web_keys(0); e.render(20, noPad);
assert(noPad.every((x) => x === 0), 'black keys do not audition pads');
assert.equal(e.ex.web_flash_writes_count(), beforePreview, 'preview leaves the saved bank untouched');
e.tap(SAVE); e.tap(SAVE);
const edited = new DataView(e.nor().buffer, e.nor().byteOffset + 0xa0000, 512);
assert.equal(edited.getUint32(68, true), chops.getUint32(68, true) - 14);
assert.deepEqual(e.nor().subarray(0xa0200, 0xa1400), d.nor().subarray(0xa0200, 0xa1400));
e.ex.web_keys(1 << 2); e.ex.web_render(1024);
assert(new Float32Array(e.ex.memory.buffer, e.ex.web_out_l(), 1024).some((v) => Math.abs(v) > .002), 'trimmed slice plays from physical key');
e.ex.web_keys(0); e.render(100);
e.tap(REC); assert.equal(e.ex.web_record_state(), 0); assert(e.ex.web_test_rec_mask() & (1 << 4));
e.render(2200); assert.equal(e.ex.web_playing(), 1, 'HOME REC starts live recording as before');
e.key(4);
assert(Array.from({length: 64}, (_, i) => e.ex.web_test_step_note(i)).includes(57),
  'a note records normally after starting with REC alone');
e.tap(PLAY); e.render(1000);
assert.equal(e.ex.web_playing(), 0, 'PLAY while armed waits for a white key');
e.key(1);
assert.equal(e.ex.web_playing(), 0, 'a black key does not start the transport');
e.tap(PLAY); e.key(2);
assert.equal(e.ex.web_playing(), 0, 'a second PLAY cancels the pending start');
e.tap(PLAY); e.tap(REC); e.key(2);
assert.equal(e.ex.web_playing(), 0, 'disarming REC cancels the pending start');
e.tap(REC); e.render(2200); e.tap(PLAY); e.key(2);
assert.equal(e.ex.web_playing(), 1, 'a white key starts recording');
assert.equal(e.ex.web_test_step_note(0), 55, 'the starting key is written onto the very first step');
e.tap(PLAY); e.tap(REC); e.tap(PLAY);
assert.equal(e.ex.web_playing(), 1, 'unarmed PLAY starts immediately');
e.tap(REC);
assert.equal(e.ex.web_playing(), 1, 'REC still overdubs during playback');
e.tap(PLAY);

{
  const p = await device();
  const padZones = (d, slot = 0) => {
    const flash = d.nor(), base = 0xa0000 + slot * 0x14000;
    const h = new DataView(flash.buffer, flash.byteOffset + base, 512);
    return new Map(Array.from({length: h.getUint8(6)}, (_, i) => {
      const z = 32 + 28 * i;
      const count = h.getUint32(z + 4, true), start = base + 512 + h.getUint32(z, true);
      return [h.getUint8(z + 25), {
        data: flash.slice(start, start + Math.ceil(count / 2)),
        count, rate: h.getUint32(z + 16, true),
        cut: [h.getUint32(z + 8, true), h.getUint32(z + 12, true) + 1],
        seed: [h.getInt16(z + 22, true), h.getUint8(z + 24)],
        gain: h.getUint16(480 + i * 2, true)
      }];
    }));
  };
  const alt = pcm.subarray(0, 17640).map((value) => Math.round(value / 7));
  const record = (signal) => { p.tap(REC); p.feed(signal); p.tap(REC); };
  p.turn(1, 4); p.open(); p.ex.web_input_on(1); p.turn(5, 2);
  record(pcm.subarray(0, 22052)); p.tap(SAVE);
  assert.equal(p.ex.web_record_state(), 1, 'saving a pad stays in the sampler');
  const pad1 = padZones(p).get(53);
  assert(pad1 && pad1.count === 5513);
  p.key(2); p.turn(4, 1); record(alt); p.tap(SAVE);
  const bank = padZones(p);
  assert.equal(bank.size, 2);
  assert.deepEqual(bank.get(53), pad1, 'adding a pad keeps the first take and its normalization byte for byte');
  assert.equal(bank.get(55).rate, 16384);
  assert.notEqual(bank.get(55).gain, pad1.gain, 'each pad keeps its own normalization');
  p.key(0); p.turn(5, 20); p.turn(6, -25);
  const waveEdges = (d) => {
    const screen = new Uint16Array(d.ex.memory.buffer, d.ex.web_screen(), 240 * 240);
    return [screen[88 * 240 + 12], screen[88 * 240 + 227]];
  };
  const fullEdges = waveEdges(p);
  p.tap(SEL);
  const zoomEdges = waveEdges(p);
  assert(zoomEdges[0] !== fullEdges[0] && zoomEdges[1] !== fullEdges[1], 'SEL fits START and END to the waveform edges');
  p.tap(SEL);
  assert.deepEqual(waveEdges(p), fullEdges, 'SEL returns to the full take');
  p.tap(SEL); p.turn(5, 2);
  assert.notEqual(waveEdges(p)[0], zoomEdges[0], 'tightening START keeps the zoomed context until refitted');
  p.tap(SEL);
  assert.deepEqual(waveEdges(p), zoomEdges, 'SEL recenters on the latest trim');
  const preview = (d) => {
    const audio = [];
    d.ex.web_keys(1); d.render(220, audio);
    d.ex.web_keys(0); d.render(20);
    const start = audio.findIndex((x) => x !== 0);
    assert(start >= 0, 'the pad preview produces sound');
    return audio.slice(start, audio.findLastIndex((x) => x !== 0) + 1);
  };
  const beforeSave = preview(p);
  p.ex.web_test_flash_fail(1); p.tap(SAVE);
  p.ex.web_test_flash_fail(-1); p.tap(SAVE);
  const trimmed = padZones(p).get(53);
  const start = 22 * 44, end = pad1.count - 25 * 44;
  assert.deepEqual(trimmed.cut, [0, end - start], 'a trimmed pad is stored at the new length');
  assert.equal(trimmed.count, end - start);
  const kept = pad1.data.slice(start / 2, Math.ceil(end / 2));
  kept[kept.length - 1] &= 15;
  assert.deepEqual(trimmed.data, kept, 'only the retained ADPCM codes are stored, including an odd final sample');
  assert.deepEqual(padZones(p).get(55), bank.get(55));
  assert.deepEqual(preview(p), beforeSave, 'after a save retry, the cropped pad auditions exactly as before SAVE');
  p.tap(EDIT); p.key(4); p.turn(4, -2); p.tap(REC); p.feed(enough, [1024]);
  const used = trimmed.data.length + bank.get(55).data.length;
  assert.equal(p.ex.web_record_samples(), MAX_SAMPLES - 2 * used, 'the next pad can record into the reclaimed capacity');
  p.tap(EDIT);
  p.key(2); record(alt.subarray(0, 8000));
  p.ex.web_test_flash_fail(0); p.tap(SAVE);
  p.ex.web_test_flash_fail(-1); p.tap(SAVE);
  assert.equal(p.ex.web_record_state(), 1);
  assert.deepEqual(padZones(p).get(53), trimmed, 'retrying a failed save keeps the other pads');
  assert.equal(padZones(p).get(55).count, 1000, 'replacing a pad reclaims its old audio space');
  const whiteKeys = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
  for (const key of whiteKeys.slice(2)) {
    p.key(key); record(pcm.subarray(0, 1024)); p.tap(SAVE);
  }
  assert.equal(padZones(p).size, 16);
  assert.deepEqual([...padZones(p).keys()].sort((x, y) => x - y), whiteKeys.map((key) => key + 53));
  assert.deepEqual(padZones(p).get(53), trimmed, 'the first pad survives all 15 independent recordings');
  p.turn(3, 1); p.key(4); record(alt); p.tap(SAVE);
  assert.equal(padZones(p, 1).size, 1, 'another USR bank has an independent pad kit');
  p.turn(3, -1); p.key(0); p.tap(FX); p.tap(FX); p.tap(SAVE);
  assert.deepEqual(padZones(p).get(53), trimmed, 'resaving a compact pad retains its decoder state');
  p.tap(HOME); p.render(2200);

  const rebooted = await device(storeSectors(p.nor()));
  assert.deepEqual(padZones(rebooted), padZones(p));
  const play = (key) => {
    const audio = [];
    rebooted.ex.web_keys(1 << key); rebooted.render(80, audio);
    rebooted.ex.web_keys(0); rebooted.render(300);
    return peakOf(audio);
  };
  assert(play(1) < 0.001, 'unassigned black keys stay silent');
  assert(play(0) > 0.01 && play(2) > 0.01, 'both recorded pads play on their white keys after reboot');
  rebooted.open(OCTDN);
  assert.equal(rebooted.ex.web_record_state(), 3, 'saved independent pads reopen in the trim screen');
  assert.deepEqual(waveEdges(rebooted), zoomEdges, 'the compact pad fills the wave display');
  assert.deepEqual(preview(rebooted), beforeSave, 'the decoder seed and preview survive reboot');

  // Recreate an existing un-compacted pad with odd START by prefixing a zero ADPCM code.
  const legacy = p.nor().slice();
  const base = 0xa0000, h = new DataView(legacy.buffer, base, 512);
  const z = 32 + 28 * [...padZones(p).keys()].indexOf(53);
  const offset = h.getUint32(16, true), padded = new Uint8Array(Math.ceil((pad1.count + 1) / 2));
  for (let i = 0; i < padded.length; i++) {
    padded[i] = (pad1.data[i] << 4) | (i ? pad1.data[i - 1] >> 4 : 0);
  }
  legacy.set(padded, base + 512 + offset);
  h.setUint32(16, offset + padded.length, true);
  h.setUint32(20, crc32(legacy.subarray(base + 512, base + 512 + offset + padded.length)), true);
  h.setUint32(z, offset, true);
  h.setUint32(z + 4, pad1.count + 1, true);
  h.setUint32(z + 8, start + 1, true);
  h.setUint32(z + 12, end, true);
  const migrated = await device(storeSectors(legacy));
  migrated.open(OCTDN);
  assert.equal(migrated.ex.web_record_samples(), pad1.count + 1);
  assert.deepEqual(preview(migrated), beforeSave, 'an older pad still auditions at its original trim');
  migrated.tap(SAVE);
  assert.deepEqual(padZones(migrated), padZones(p), 'SAVE compacts an existing odd-start pad without touching the other pads');
  assert.equal(new DataView(migrated.nor().buffer, migrated.nor().byteOffset + base).getUint32(16, true), offset);

  rebooted.tap(HOME);
  const page = (d) => {
    const text = new Uint8Array(d.ex.memory.buffer, d.ex.web_test_page_title(), 32);
    return new TextDecoder().decode(text.subarray(0, text.indexOf(0)));
  };
  const pages = Array.from({length: 6}, () => { rebooted.tap(SEQ); return page(rebooted); });
  assert.deepEqual(pages, ['NOTES', 'FEEL', 'PATTERN', 'AUTOMATION', 'SONG', 'SAMPLE GRID']);
  const audition = [];
  rebooted.ex.web_keys(1 << 3); rebooted.render(120, audition);
  rebooted.ex.web_keys(0); rebooted.render(100);
  assert(peakOf(audition) > 0.01, 'the second black key auditions the second recorded pad');
  rebooted.key(0);
  assert.equal(rebooted.ex.web_test_step_hits(0), 2, 'white keys toggle the selected lane');
  rebooted.ex.web_keys(1 << 20); rebooted.render(60); // ACC, the ninth black key
  rebooted.ex.web_keys((1 << 20) | 1); rebooted.render(60);
  rebooted.ex.web_keys(0); rebooted.render(60);
  assert.equal(rebooted.ex.web_test_step_hits(0), 0x0202, 'ACC accents just the selected pad');
  rebooted.key(1); rebooted.key(0);
  assert.equal(rebooted.ex.web_test_step_hits(0), 0x0203, 'two pads share a step');
  rebooted.key(0);
  assert.equal(rebooted.ex.web_test_step_hits(0), 0x0202, 'turning off a hit keeps the other pad');
  rebooted.render(400);
  const sequenced = [];
  rebooted.ex.web_buttons(1 << PLAY); rebooted.render(120, sequenced);
  rebooted.ex.web_buttons(0); rebooted.render(60);
  assert(peakOf(sequenced) > 0.01, 'PLAY triggers the Pad Takes bank from the step grid');
  rebooted.tap(PLAY);
  rebooted.tap(SEQ);
  assert.equal(page(rebooted), 'NOTES', 'the grid wraps to the existing NOTES page');
  rebooted.render(24000);
  const gridReloaded = await device(storeSectors(rebooted.nor()));
  assert.equal(gridReloaded.ex.web_test_step_hits(0), 0x0202, 'hits and accents survive a reboot');
}

{
  const factory = await device();
  factory.turn(1, 4 - factory.ex.web_selected_track());
  for (let i = 0; i < 3; i++) factory.tap(SEQ);
  factory.turn(3, 16); // PATTERN > LEN
  for (let i = 0; i < 3; i++) factory.tap(SEQ);
  factory.key(1); factory.key(25); factory.key(0);
  assert.equal(factory.ex.web_test_step_hits(16), 1, 'the last black key opens steps 17–32 on a factory SAMPLE track');
  factory.key(22); factory.key(0);
  assert.equal(factory.ex.web_test_step_hits(0), 1, 'the previous page key returns to steps 1–16');
}

console.log('record: peak normalization, persisted NORM switch, PCM parity, 16 pads, trim, overwrites and failure paths OK');
