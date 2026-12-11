// SPDX-License-Identifier: GPL-3.0-only
// Source selection only. The actual capture, bank selection and SAVE are firmware C.
import { translate } from './locale.js';

export function setupSampler({ getContext, getNode, ensureReady, previewCut }) {
  const $ = (id) => document.getElementById(id);
  const tabCaptureUnavailable = translate('Tab capture is unavailable in this browser. Open the emulator in Chrome or Edge.',
    'Захват вкладки недоступен в этом браузере. Открой эмулятор в Chrome или Edge.');
  let source = null, stream = null, buffer = null, busy = false;
  const say = (text) => { $('sample-status').textContent = text; };
  function stop() {
    if (source) {
      try { source.stop?.(); } catch {}
      source.disconnect(); source = null;
    }
    stream?.getTracks().forEach((track) => track.stop()); stream = null;
    getNode()?.port.postMessage({ type: 'input', on: false });
    $('sample-stop').disabled = true;
    $('sample-record').disabled = busy;
  }
  async function run(action) {
    if (busy) return;
    busy = true; $('sample-record').disabled = true;
    try { await action(); }
    catch (error) {
      stop();
      say(error.name === 'NotSupportedError' ? tabCaptureUnavailable : error.message || String(error));
    }
    finally { busy = false; $('sample-record').disabled = false; }
  }
  const ready = () => {
    if (!getNode() || !getContext()) throw new Error(translate('Power on the FM-1 first.', 'Сначала включи FM1.'));
    return getContext();
  };
  $('sample-file').addEventListener('change', () => run(async () => {
    const ac = ready(), file = $('sample-file').files[0]; if (!file) return;
    stop();
    if (file.size > 64 * 1024 * 1024) throw new Error(translate('Choose an audio file up to 64 MiB.', 'Выбери аудиофайл до 64 МиБ.'));
    buffer = await ac.decodeAudioData(await file.arrayBuffer());
    if (buffer.duration > 120) { buffer = null; throw new Error(translate('Choose a recording up to two minutes long.', 'Выбери запись до двух минут.')); }
    $('sample-source').value = 'file';
    $('sample-record').textContent = translate('Send file to emulator', 'Подать файл в эмулятор');
    say(translate(`${file.name} is ready. Send it to the emulator, then record with the FM-1 controls.`, `${file.name} готов. Подай файл в эмулятор, затем записывай кнопками FM1.`));
    $('sample-file').value = '';
  }));
  $('sample-record').addEventListener('click', () => run(async () => {
    if ($('sample-source').value === 'tab' && !navigator.mediaDevices?.getDisplayMedia) throw new Error(tabCaptureUnavailable);
    const starting = ensureReady ? ensureReady() : Promise.resolve(ready());
    starting.catch(() => {});
    stop();
    const capture = $('sample-source').value === 'tab' ? navigator.mediaDevices.getDisplayMedia({ video: true, audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false, suppressLocalAudioPlayback: false } }) : null;
    if (capture) stream = await capture;
    const ac = await starting; await ac.resume();
    if ($('sample-source').value === 'file') {
      if (!buffer) throw new Error(translate('Choose an audio file first.', 'Сначала выбери аудиофайл.'));
      source = ac.createBufferSource(); source.buffer = buffer; source.loop = true;
    } else {
      if ($('sample-source').value === 'tab') { /* source already selected by the user above */ }
      else {
        const device = $('sample-device').value;
        stream = await navigator.mediaDevices.getUserMedia({ audio: {
          ...(device ? { deviceId: { exact: device } } : {}),
          echoCancellation: false, noiseSuppression: false, autoGainControl: false,
        }});
      }
      if (!stream.getAudioTracks().length) throw new Error(translate('The selected source has no audio. Enable tab audio sharing.', 'У выбранного источника нет звука. Включи передачу аудио вкладки.'));
      const current = stream;
      stream.getTracks().forEach((track) => track.addEventListener('ended', () => {
        if (stream === current) { stop(); say(translate('Source disconnected. Press SAVE on the FM-1 to keep the take.', 'Источник отключён. Сохрани дубль кнопкой SAVE на FM1.')); }
      }, { once: true }));
      source = ac.createMediaStreamSource(stream);
      const selected = $('sample-device').value, devices = await navigator.mediaDevices.enumerateDevices();
      $('sample-device').replaceChildren(new Option(translate('Default input', 'Вход по умолчанию'), ''),
        ...devices.filter((d) => d.kind === 'audioinput').map((d) => new Option(d.label || translate('Audio input', 'Аудиовход'), d.deviceId)));
      $('sample-device').value = selected;
    }
    source.connect(getNode()); source.start?.();
    getNode().port.postMessage({ type: 'input', on: true });
    $('sample-stop').disabled = false;
    say(translate('USB input connected. Select a SAMPLE track and open USB SAMPLE. REC starts or stops recording, SAVE keeps the take and HOME cancels it.', 'USB-вход подан. Выбери SAMPLE-дорожку и открой USB SAMPLE. Внутри REC — старт/стоп, SAVE — сохранить, HOME — отменить.'));
  }));
  $('sample-stop').addEventListener('click', () => { stop(); say(translate('USB input disconnected. Press SAVE on the FM-1 to keep the take.', 'USB-вход отключён. SAVE на FM1 сохраняет дубль.')); });
  $('sample-listen').addEventListener('click', () => run(async () => {
    const ac = ready(), node = getNode(); await ac.resume();
    const inspect = () => new Promise((resolve, reject) => {
      const id = Math.random();
      const listener = ({ data }) => {
        if (data.type !== 'inspect-result' || data.id !== id) return;
        clearTimeout(timeout); node.port.removeEventListener('message', listener); resolve(data);
      };
      const timeout = setTimeout(() => { node.port.removeEventListener('message', listener); reject(new Error(translate('The emulator did not respond.', 'Эмулятор не ответил.'))); }, 3000);
      node.port.addEventListener('message', listener); node.port.postMessage({ type: 'inspect', id });
    });
    const info = await inspect();
    if (info.state === 3) {
      await previewCut();
      say(translate('In SAMPLE TRIM, PLAY starts and stops preview of the current trim range.', 'В SAMPLE TRIM кнопка PLAY запускает и останавливает прослушивание текущей обрезки.'));
      return;
    }
    if (info.state !== 0) {
      say(translate('Press SAVE on the FM-1 panel to keep the take. If you see REPLACE THIS BANK?, press SAVE again.', 'Сначала сохрани дубль кнопкой SAVE на панели FM1. Если написано REPLACE THIS BANK? — нажми SAVE ещё раз.'));
      return;
    }
    $('sample-listen').disabled = true;
    say(translate('Previewing the recording on the selected track…', 'Прослушиваю запись на выбранной дорожке…'));
    node.port.postMessage({ type: 'midi', data: [0x90 + info.track, 60, 120] });
    let peak = 0;
    try {
      const duration = Math.min(8000, Math.max(1500, info.samples / 22050 * 1000 + 150));
      for (let elapsed = 0; elapsed < duration; elapsed += 100) {
        await new Promise((resolve) => setTimeout(resolve, 100));
        peak = Math.max(peak, (await inspect()).peak);
      }
    } finally {
      node.port.postMessage({ type: 'midi', data: [0x80 + info.track, 60, 0] });
      $('sample-listen').disabled = false;
    }
    say(peak > 0.001
      ? translate('Recording played. Use the keys to play it or PLAY to start the sequencer.', 'Запись проиграна. Её также можно играть клавишами. PLAY запускает секвенсор.')
      : translate('Playback was silent. Check MASTER, the track level and MUTE. The take may have captured silence if the input meter showed no signal.', 'Движок выдал тишину. Проверь MASTER, громкость и MUTE выбранной дорожки. Если входной уровень был нулевым, в банк попала тишина.'));
  }));
  $('sample-source').addEventListener('change', () => {
    stop(); $('sample-device').disabled = $('sample-source').value !== 'mic';
    $('sample-record').textContent = $('sample-source').value === 'tab'
      ? translate('Choose a tab with audio', 'Выбрать вкладку со звуком')
      : translate('Send audio to emulator', 'Подать звук в эмулятор');
  });
  addEventListener('pagehide', stop);
}
