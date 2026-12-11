// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { spawnSync } from 'node:child_process';
import { SAMPLE_RATE, MAX_SAMPLES, encodeSlot } from './sampler.js';
import { storeSectors, restoreSectors } from './worklet.js';

const wasm = fs.readFileSync('build/emu/felucca.wasm');
const sample = Float32Array.from({ length: SAMPLE_RATE }, (_, i) => Math.round(Math.sin(i * 2 * Math.PI * 330 / SAMPLE_RATE) * 20000) / 32768);
const slot = encodeSlot(sample, 'TEST_C4');
const python = process.env.PYTHON || (process.platform === 'win32' ? '.tools/venv/Scripts/python.exe' : 'python3');
const reference = spawnSync(python, ['-c',
  "import sys,json,base64; sys.path.insert(0,'tools'); import sampleio; s=json.load(sys.stdin); h,d=sampleio.user_slot('TEST_C4',[(s,60,None,None)]); print(base64.b64encode(h.ljust(512,b'\\0')+d).decode())"],
  { input: JSON.stringify(Array.from(sample, (v) => Math.round(v * 32768))), encoding: 'utf8' });
assert.equal(reference.status, 0, reference.stderr);
assert.deepEqual(slot, new Uint8Array(Buffer.from(reference.stdout.trim(), 'base64')), 'FSMP bytes match original Python encoder');
assert.throws(() => encodeSlot(new Float32Array(MAX_SAMPLES + 1)));
assert.throws(() => encodeSlot(new Float32Array()));
assert.throws(() => encodeSlot(new Float32Array([NaN])));
assert.equal(encodeSlot(new Float32Array(MAX_SAMPLES)).length, 0x14000);

async function device(saved) {
  const { instance } = await WebAssembly.instantiate(wasm, {}), ex = instance.exports;
  ex._initialize(); ex.web_nor_erase();
  if (saved) restoreSectors(new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()), saved);
  ex.web_boot();
  function render(ms) {
    const frames = Math.round(ms * 44.1), out = new Float32Array(frames);
    for (let i = 0; i < frames; i += 128) {
      const n = Math.min(128, frames - i); ex.web_render(n);
      out.set(new Float32Array(ex.memory.buffer, ex.web_out_l(), n), i);
    }
    assert(out.every(Number.isFinite), 'finite firmware audio'); return out;
  }
  render(1000);
  return { ex, render,
    install(bytes, bank = 0, track = 5, length = bytes.length) {
      new Uint8Array(ex.memory.buffer, ex.web_obj_buf(), bytes.length).set(bytes);
      return ex.web_sample_install(bank, track, length);
    },
    nor: () => new Uint8Array(ex.memory.buffer, ex.web_nor(), ex.web_nor_size()),
  };
}
const d = await device();
assert.equal(d.install(slot), 0);
assert.equal(d.ex.web_sample_count(0), 1);
assert.equal(d.ex.web_selected_track(), 5);
assert.deepEqual(d.nor().slice(0xa0000, 0xa0000 + slot.length), slot);
const before = d.nor().slice();
const corrupt = slot.slice(); corrupt[600] ^= 1;
assert.equal(d.install(corrupt), -1);
assert.equal(d.install(slot, 3), -1);
assert.equal(d.install(slot, 0, 6), -1);
assert.equal(d.install(slot, 0, 5, slot.length - 1), -1);
assert.deepEqual(d.nor(), before, 'rejected imports leave all NOR untouched');
d.ex.web_buttons(1 << 10); d.render(100); d.ex.web_buttons(0); d.render(100);
assert.equal(d.ex.web_playing(), 1);
const playingFlash = d.nor().slice();
assert.equal(d.install(slot), -2, 'upload is refused during playback');
assert.deepEqual(d.nor(), playingFlash);
d.ex.web_buttons(1 << 10); d.render(100); d.ex.web_buttons(0); d.render(100);
assert.equal(d.ex.web_playing(), 0);
assert.equal(d.install(encodeSlot(sample, 'SECOND'), 1, 4), 0);
assert.equal(d.ex.web_sample_count(0), 1); assert.equal(d.ex.web_sample_count(1), 1);
d.render(3000); // stopped and quiet: save the assigned sounds as well as the banks
const saved = storeSectors(d.nor());
const restored = await device(saved);
assert.equal(restored.ex.web_selected_track(), 4, 'the assigned track and project are restored');
assert.equal(restored.ex.web_sample_count(0), 1); assert.equal(restored.ex.web_sample_count(1), 1);
assert.deepEqual(restored.nor().slice(0xa0000, 0xc8000), d.nor().slice(0xa0000, 0xc8000));

async function hear(pcm) {
  const inst = await device(); assert.equal(inst.install(encodeSlot(pcm)), 0);
  inst.render(100); inst.ex.web_midi(0x95, 60, 110); return inst.render(500);
}
const sound = await hear(sample), silence = await hear(new Float32Array(SAMPLE_RATE));
const peak = (x) => x.reduce((a, b) => Math.max(a, Math.abs(b)), 0);
assert(peak(sound) > 0.01, 'uploaded sample sounds through original SAMPLE');
assert(peak(silence) < 1e-5, 'an uploaded silent sample is silent, rather than the missing-sample fallback');
console.log(`sampler: FSMP parity, bounds, CRC, playback guard, 4+2 banks, persistence and actual audio OK (peak ${peak(sound).toFixed(3)})`);
