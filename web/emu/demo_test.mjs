// SPDX-License-Identifier: GPL-3.0-only
import assert from 'node:assert/strict';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';
const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright-core');
const browser = await chromium.launch({ headless: true });
try {
  const page = await browser.newPage({ viewport: { width: 1280, height: 1100 } }), errors = [];
  page.on('pageerror', (error) => errors.push(error.message));
  await page.addInitScript(() => {
    navigator.mediaDevices.getUserMedia = async () => { throw new Error('Demo must not open a microphone'); };
    navigator.mediaDevices.getDisplayMedia = async () => { throw new Error('Demo must not capture a screen'); };
    navigator.requestMIDIAccess = async () => { throw new Error('Demo must not open MIDI hardware'); };
  });
  await page.goto((process.env.FM1_URL || 'http://127.0.0.1:8790/emu/') + '?demo=1');
  await page.getByRole('link', { name: 'Русский' }).click();
  assert.equal(new URL(page.url()).searchParams.get('demo'), '1');
  assert.equal(await page.locator('html').getAttribute('lang'), 'ru');
  assert.equal(await page.locator('#go').textContent(), 'Запустить проверку');
  await page.getByRole('link', { name: 'English' }).click();
  assert.equal(await page.locator('html').getAttribute('lang'), 'en');
  const saved = JSON.stringify({ 655360: 'cHJvamVjdA==' });
  await page.evaluate((saved) => localStorage.setItem('skiff-emu-flash', saved), saved);
  await page.locator('#demo-link').click();
  await page.waitForFunction(() => document.querySelector('#demo-progress').textContent.startsWith('Test passed'), null, { timeout: 20000 });
  assert.equal(await page.evaluate(() => localStorage.getItem('skiff-emu-flash')), saved, 'ordinary session saves stay untouched');
  assert(await page.locator('.sampler').isHidden());
  assert(await page.locator('#demo-retry').isHidden());
  await page.locator('#demo-replay').click();
  await page.waitForFunction(() => !document.querySelector('#demo-replay').disabled);
  const out = fileURLToPath(new URL('../../build/qa/', import.meta.url)); fs.mkdirSync(out, { recursive: true });
  await page.screenshot({ path: out + 'guided-demo.png', fullPage: true });
  assert.deepEqual(errors, []);
  console.log('demo: one click records, saves and plays via firmware C; ordinary saves unchanged; no device permissions; replay OK');
} finally { await browser.close(); }
