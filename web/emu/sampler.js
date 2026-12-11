// SPDX-License-Identifier: GPL-3.0-only
// Hybrid Lab. FSMP layout and IMA encoder after SKIFF's web/editor.html,
// copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments.
export const SAMPLE_RATE = 22050;
export const SLOT_SIZE = 0x14000;
export const MAX_SAMPLES = (SLOT_SIZE - 512) * 2;
export const MAX_SECONDS = MAX_SAMPLES / SAMPLE_RATE;
const STEPS = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,
  97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,
  963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
  5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,
  24623,27086,29794,32767];
const ADJUST = [-1,-1,-1,-1,2,4,6,8];

export function crc32(bytes) {
  let c = -1;
  for (const b of bytes) {
    c ^= b;
    for (let i = 0; i < 8; i++) c = (c >>> 1) ^ ((c & 1) ? 0xedb88320 : 0);
  }
  return (c ^ -1) >>> 0;
}

export function encodeSlot(samples, name = 'SAMPLE', root = 60) {
  if (!samples.length || samples.length > MAX_SAMPLES || !Number.isInteger(root) || root < 0 || root > 127)
    throw new Error('Недопустимая длина семпла или корневая нота.');
  const bytes = new Uint8Array(512 + Math.ceil(samples.length / 2));
  const view = new DataView(bytes.buffer);
  let pred = 0, index = 0;
  for (let i = 0; i < samples.length; i++) {
    if (!Number.isFinite(samples[i])) throw new Error('В аудио есть недопустимые значения.');
    const pcm = Math.max(-32768, Math.min(32767, Math.round(samples[i] * 32768)));
    const step = STEPS[index];
    let diff = pcm - pred, code = 0, delta = step >> 3;
    if (diff < 0) { code = 8; diff = -diff; }
    if (diff >= step) { code |= 4; diff -= step; delta += step; }
    if (diff >= (step >> 1)) { code |= 2; diff -= step >> 1; delta += step >> 1; }
    if (diff >= (step >> 2)) { code |= 1; delta += step >> 2; }
    pred = Math.max(-32768, Math.min(32767, code & 8 ? pred - delta : pred + delta));
    index = Math.max(0, Math.min(88, index + ADJUST[code & 7]));
    bytes[512 + (i >> 1)] |= code << ((i & 1) * 4);
  }
  view.setUint32(0, 0x504d5346, true);
  view.setUint16(4, 1, true);
  bytes[6] = 1;
  const ascii = name.toUpperCase().replace(/[^\x20-\x7e]/g, '').slice(0, 8) || 'SAMPLE';
  [...ascii].forEach((c, i) => { bytes[8 + i] = c.charCodeAt(0); });
  view.setUint32(16, bytes.length - 512, true);
  view.setUint32(20, crc32(bytes.subarray(512)), true);
  [0, samples.length, 0, samples.length - 1, 32768].forEach((v, i) => view.setUint32(32 + i * 4, v, true));
  view.setInt16(52, root * 16, true);
  bytes[58] = 127;
  return bytes;
}
