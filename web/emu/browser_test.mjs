// SPDX-License-Identifier: GPL-3.0-only
// Actual firmware panel recording, with a synthetic USB source / microphone.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright-core');
const root = fileURLToPath(new URL('../../', import.meta.url));
const out = path.join(root, 'build/qa'); fs.mkdirSync(out, { recursive: true });
const wav = Buffer.alloc(44 + 44100);
wav.write('RIFF'); wav.writeUInt32LE(wav.length - 8, 4); wav.write('WAVEfmt ', 8);
wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
wav.writeUInt32LE(22050, 24); wav.writeUInt32LE(44100, 28); wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34);
wav.write('data', 36); wav.writeUInt32LE(44100, 40);
for (let i = 0; i < 22050; i++) wav.writeInt16LE(Math.round(Math.sin(i * 2 * Math.PI * 440 / 22050) * 16000), 44 + i * 2);
const fixture = path.join(out, 'input.wav'); fs.writeFileSync(fixture, wav);
const browser = await chromium.launch({ headless: true, args: [
  '--autoplay-policy=no-user-gesture-required', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream',
] });
try {
  const context = await browser.newContext({ viewport: { width: 1440, height: 1200 }, permissions: ['microphone'] });
  const page = await context.newPage(), errors = [];
  await page.addInitScript(() => {
    const original = navigator.mediaDevices.getUserMedia.bind(navigator.mediaDevices);
    globalThis.testStreams = [];
    navigator.mediaDevices.getUserMedia = async (...args) => {
      const stream = await original(...args); testStreams.push(stream); return stream;
    };
  });
  page.on('pageerror', (error) => errors.push(error.message));
  page.on('response', (response) => { if (response.status() >= 400) errors.push(`${response.status()} ${response.url()}`); });
  const rec = () => page.getByRole('button', { name: 'REC', exact: true }).click();
  const save = () => page.getByRole('button', { name: 'SAVE', exact: true }).click();
  const openSampler = () => page.locator('#sample-open').click();
  await page.goto(process.env.FM1_URL || 'http://127.0.0.1:8790/emu/');
  assert.equal(await page.locator('html').getAttribute('lang'), 'en');
  assert.equal(await page.locator('#go').textContent(), 'Power on FM-1');
  await page.locator('#go').click(); await page.locator('#start').waitFor({ state: 'hidden' });
  await page.waitForTimeout(1000);
  await page.locator('#sample-file').setInputFiles(fixture);
  await page.waitForFunction(() => document.querySelector('#sample-status').textContent.includes('input.wav'));
  await page.locator('#sample-record').click();
  await page.waitForFunction(() => document.querySelector('#sample-status').textContent.includes('USB input connected'));
  for (let i = 0; i < 4; i++) { await page.keyboard.press('ArrowRight'); await page.waitForTimeout(80); }
  await openSampler(); await page.waitForTimeout(150);
  await page.screenshot({ path: path.join(out, 'record-ready.png'), fullPage: true });
  await rec(); await page.waitForTimeout(1000);
  await page.screenshot({ path: path.join(out, 'recording.png'), fullPage: true });
  await rec(); await page.waitForTimeout(100); await save();
  await page.waitForFunction(() => JSON.parse(localStorage.getItem('skiff-emu-flash') || '{}')[0xa0000]);
  const n = await page.evaluate(() => {
    const bytes = Uint8Array.from(atob(JSON.parse(localStorage.getItem('skiff-emu-flash'))[0xa0000]), (c) => c.charCodeAt(0));
    return new DataView(bytes.buffer).getUint32(36, true);
  });
  assert(n > 18000 && n < 30000, 'panel REC captured about one second of real input PCM');
  await page.waitForFunction(() => JSON.parse(localStorage.getItem('skiff-emu-flash') || '{}')[0xe5000]);
  await page.locator('#sample-trim').click(); await page.waitForTimeout(150);
  await page.screenshot({ path: path.join(out, 'sample-trim.png'), fullPage: true });
  await page.locator('#sample-listen').click();
  await page.waitForFunction(() => document.querySelector('#sample-status').textContent.includes('current trim range'));
  await page.getByRole('button', { name: 'HOME', exact: true }).click();
  await page.reload(); await page.locator('#go').click(); await page.locator('#start').waitFor({ state: 'hidden' });
  await page.waitForTimeout(1000);
  // Record to USR2 from the fake microphone using only the native knobs/buttons.
  await page.locator('#sample-source').selectOption('mic'); await page.locator('#sample-record').click();
  await page.waitForFunction(() => document.querySelector('#sample-status').textContent.includes('USB input connected'));
  await openSampler(); await page.waitForTimeout(100);
  await page.locator('.hit.knob[aria-label="KNOB 1"]').hover(); await page.mouse.wheel(0, -100); await page.waitForTimeout(150);
  await rec(); await page.waitForTimeout(700); await rec(); await page.waitForTimeout(100); await save();
  await page.waitForFunction(() => JSON.parse(localStorage.getItem('skiff-emu-flash') || '{}')[0xb4000]);
  // A full take stops in firmware at the bank limit; overwrite requires two SAVEs.
  await openSampler(); await page.waitForTimeout(100); await rec(); await page.waitForTimeout(7900);
  await save(); await page.waitForTimeout(120); await save();
  await page.waitForFunction(() => {
    const raw = JSON.parse(localStorage.getItem('skiff-emu-flash') || '{}')[0xb4000];
    if (!raw) return false;
    const bytes = Uint8Array.from(atob(raw), (c) => c.charCodeAt(0));
    return new DataView(bytes.buffer).getUint32(36, true) === 162816;
  });
  await page.locator('#sample-stop').click();
  assert(await page.evaluate(() => testStreams.every((s) => s.getTracks().every((t) => t.readyState === 'ended'))), 'disconnect releases the source');
  await page.screenshot({ path: path.join(out, 'desktop.png'), fullPage: true });
  await page.setViewportSize({ width: 390, height: 844 }); await page.waitForTimeout(300);
  assert(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), 'no mobile overflow');
  await page.screenshot({ path: path.join(out, 'mobile.png'), fullPage: true });
  assert.deepEqual(errors, [], 'no browser exceptions / failed requests');
  console.log('browser: native USB SAMPLE screen, panel REC/STOP/SAVE, file PCM, microphone, USR1/2, reboot, automatic limit, overwrite confirmation and mobile OK');
} finally { await browser.close(); }
