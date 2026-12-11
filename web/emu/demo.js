// SPDX-License-Identifier: GPL-3.0-only
// A guided test in an empty, non-persistent emulator session. All REC / SAVE
// operations go through the firmware panel; only the USB source is simulated.
import { translate } from './locale.js';

export async function runRecordingDemo({ node, context, status }) {
  let nextId = 0, oscillator = null, gain = null;
  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
  const send = (message) => node.port.postMessage(message);
  const inspect = () => new Promise((resolve, reject) => {
    const id = ++nextId;
    const listener = ({ data }) => {
      if (data.type !== 'inspect-result' || data.id !== id) return;
      clearTimeout(timeout); node.port.removeEventListener('message', listener); resolve(data);
    };
    const timeout = setTimeout(() => { node.port.removeEventListener('message', listener); reject(new Error(translate('The emulator did not respond. Reload the page and try again.', 'Эмулятор не ответил. Обнови страницу и повтори проверку.'))); }, 4000);
    node.port.addEventListener('message', listener); send({ type: 'inspect', id });
  });
  const press = async (mask) => {
    send({ type: 'buttons', mask }); await wait(90);
    send({ type: 'buttons', mask: 0 }); await wait(90);
  };
  const tap = (bit) => press(1 << bit);
  try {
    status(translate('1/5 · Selecting track T5 with the SAMPLE engine.', '1/5 · Выбираю дорожку T5 с движком SAMPLE.'));
    await wait(650);
    for (let i = 0; i < 4; i++) { send({ type: 'enc', role: 1, n: 1 }); await wait(90); }
    if ((await inspect()).track !== 4) throw new Error(translate('Could not select the demo track.', 'Не удалось выбрать пробную дорожку.'));
    oscillator = context.createOscillator(); oscillator.frequency.value = 330;
    gain = context.createGain(); gain.gain.value = 0.35;
    oscillator.connect(gain); gain.connect(node); oscillator.start();
    send({ type: 'input', on: true });
    status(translate('2/5 · Opening USB SAMPLE with HOME + OCT+.', '2/5 · Открываю USB SAMPLE сочетанием HOME + OCT+.'));
    await press((1 << 6) | (1 << 13));
    if ((await inspect()).state !== 1) throw new Error(translate('The firmware recorder did not open.', 'Не открылся экран записи прошивки.'));
    await wait(550);
    status(translate('3/5 · Recording a test sound. Watch the level and duration meters.', '3/5 · REC: записываю тестовый звук. На экране движутся полоски уровня и длительности.'));
    await tap(11); await wait(1350); await tap(11);
    const take = await inspect();
    if (take.state !== 3 || take.samples < 20000) throw new Error(translate('The firmware did not receive the test sound.', 'Прошивка не получила тестовый звук.'));
    oscillator.stop(); oscillator.disconnect(); oscillator = null; gain.disconnect(); gain = null;
    send({ type: 'input', on: false });
    status(translate('4/5 · Saving the take to demo bank USR1.', '4/5 · SAVE: сохраняю дубль в пробный банк USR1.'));
    await tap(7);
    const saved = await inspect();
    if (saved.state !== 0 || saved.bank !== 1) throw new Error(translate('The firmware did not save the demo sample.', 'Прошивка не сохранила пробный семпл.'));
    await wait(500);
    status(translate('5/5 · Playing the recorded sample. Listen for a short beep.', '5/5 · Играю записанный семпл. Сейчас должен прозвучать короткий гудок.'));
    send({ type: 'keys', mask: 1 << 7 }); await wait(350);
    if ((await inspect()).peak < 0.005) throw new Error(translate('The sample was saved, but playback was silent.', 'Семпл сохранился, но эмулятор не выдал звук.'));
    await wait(1100); send({ type: 'keys', mask: 0 });
    return { samples: take.samples };
  } finally {
    try { oscillator?.stop(); } catch {}
    oscillator?.disconnect(); gain?.disconnect();
    send({ type: 'input', on: false }); send({ type: 'buttons', mask: 0 }); send({ type: 'keys', mask: 0 });
  }
}

export async function replayDemo(node, context) {
  await context.resume();
  node.port.postMessage({ type: 'keys', mask: 1 << 7 });
  await new Promise((resolve) => setTimeout(resolve, 1400));
  node.port.postMessage({ type: 'keys', mask: 0 });
}
