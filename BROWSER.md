<!-- SPDX-License-Identifier: GPL-3.0-only -->
# FM1 Hybrid Lab firmware emulator

[English](#english) · [Русский](#русский)

## English

The FM-1 and the WebAssembly build share the C code for the USB SAMPLE screen, controls and sample bank storage. The controls above the virtual FM-1 select a source for its virtual USB input. For the hardware build and SONG controls, see [NATIVE.md](NATIVE.md#sequencer-and-projects). In **SONG**, use **K2** to select a queue entry and **K3** to set its length. **1B** means one bar, or one pass through 16 sixteenth-note steps.

### Try it in a browser

Run `start-browser.cmd` or, if the server is already running, open <http://127.0.0.1:8790/emu/>. Click **Power on FM-1**. To record, hold **HOME**, open **AUDIO → USB AUDIO** and select **BOTH** or **EXT > FM1**. This setting enables the virtual sampler input.

1. Choose an audio file, input or browser tab. When sharing a tab, include its audio and check the input meter. Audio files loop.
2. Choose a SAMPLE track using **ALGORITHM** or the left and right arrow keys. T5 starts with SAMPLE / PIANO. Use **PRESETS** to select SAMPLE on another track.
3. Stop playback, open **HOME** and click **Open USB SAMPLE**, or use **HOME + OCT+** on the panel.
4. **K1** selects the bank, **K2** the sample rate and **K3** a single sample or 16 slices. **K4** sets normalization for new takes and **FX** toggles it for the current take in the trim screen. **REC** starts and stops recording. A bank holds about 7.38, 14.77 or 22.15 seconds at 22,050, 11,025 or 7,350 Hz respectively.
5. In the waveform view, **K3 / K4** move **START / END**. A white key selects and auditions a slice and **EDIT** selects the full sample. Hold **OCT+** to move faster. **OCT−** switches between a close-up of the slice and the full waveform. **K2** switches between a single sample and 16 equal slices. **PLAY** or **Preview recording** plays the current range. Press it again to stop.
6. **SAVE** assigns the take to the selected track. Press **SAVE** again to confirm overwriting an occupied bank. **HOME** cancels the take and returns to the instrument.

When a bank is saved in slice mode, the 16 white keys play its slices. Outside USB SAMPLE, **REC** records sequencer notes as usual. To reopen a take, stop playback, select the track playing that USR bank and click **Edit sample**, or use **HOME + OCT−**. To edit a different bank, open USB SAMPLE, select the bank and press **EDIT**.

The synth engines and sequencer pause while USB SAMPLE uses the delay buffer for the new take. You can monitor the input before and during recording. **MASTER** controls monitoring volume. For a 5+1 setup, use USR1 on T6. For 4+2, use USR1 and USR2 on separate SAMPLE tracks. Banks are shared across tracks, so replacing a bank changes every track that uses it.

The browser stores samples and projects for this address and port. Wait a few seconds for autosave before closing. Clearing site data, using a private window or changing the address or port can make those saves unavailable. Click **Disconnect source** to stop the browser audio input.

### Build the emulator

Use Python 3.14 or newer, Git and Emscripten 4.0.21. The tests also need Node.js. Windows uses a local FriBiDi library.

```powershell
python -m venv .tools/venv
.tools/venv/Scripts/python.exe -m pip install -r tools/browser-requirements.txt
.tools/venv/Scripts/python.exe tools/get_windows_fribidi.py
git clone --depth 1 https://github.com/emscripten-core/emsdk.git .tools/emsdk
.tools/venv/Scripts/python.exe .tools/emsdk/emsdk.py install 4.0.21
.tools/venv/Scripts/python.exe .tools/emsdk/emsdk.py activate 4.0.21
.tools/venv/Scripts/python.exe tools/build_browser.py
.tools/venv/Scripts/python.exe tools/test_hybrid.py
```

To check a native package too, add `--native build/native-hybrid31` to the test command. On Linux or macOS, activate Emscripten, install the Python dependencies and run `python tools/build_browser.py`. The Windows FriBiDi script only applies to Windows.

For the browser test with a simulated microphone, start the local server, run `npm --prefix web ci` and `node web/node_modules/playwright-core/cli.js install chromium`, then run `npm --prefix web run test:browser`. Screenshots go to `build/qa/`. The local server serves `build/` on loopback and disables the MIDI, USB and Serial Web APIs.

## Русский

Запись теперь находится в C-коде прошивки. Экран USB SAMPLE, кнопки, кодировщик
и запись банков общие для FM1 и WebAssembly. Блок над устройством выбирает
источник для виртуального USB-входа.
Нативная сборка и управление BANKS / SONG описаны в [NATIVE.md](NATIVE.md#секвенсор-и-проекты).
В **SONG** выбери ячейку очереди ручкой **K2** и задай её длительность ручкой **K3**.
**1B** — один такт, то есть один проход 16 шагов при делении 1/16.

## Проверить в браузере

Открой `start-browser.cmd` и выбери **Русский** или перейди на
<http://127.0.0.1:8790/emu/?lang=ru>, если сервер уже запущен. Нажми **Включить FM1**.
Для записи в меню по долгому **HOME → AUDIO → USB AUDIO** выбери **BOTH**
или **EXT > FM1**. В эмуляторе эта настройка управляет виртуальным входом семплера.

1. В блоке записи выбери файл, аудиовход или вкладку. При выборе вкладки
   включи передачу её звука и проверь индикатор входа. Файл подаётся по кругу.
2. Выбери дорожку SAMPLE. По умолчанию T5 уже SAMPLE / PIANO; дорожки выбирает
   ALGORITHM (или стрелки ← →). Для любого другого трека выбери SAMPLE через PRESETS.
3. Останови транспорт, открой **HOME** и нажми **Открыть USB SAMPLE**.
   На панели то же действие выполняется сочетанием **HOME + OCT+**.
4. **K1** выбирает банк, **K2** — частоту, **K3** — один семпл или 16 срезов.
   **K4** включает и выключает нормализацию для новых записей, а **FX** в окне
   обрезки меняет её для текущего дубля.
   **REC** начинает и останавливает запись. Длительность на банк при
   22 050 / 11 025 / 7 350 Гц — примерно 7,38 / 14,77 / 22,15 секунды.
5. После остановки появится волна. **K3 / K4** двигают маркеры START / END.
   Белая клавиша выбирает и сразу проигрывает срез, **EDIT** выбирает весь семпл. Удерживай **OCT+**
   для быстрого хода. **OCT−** переключает крупный план среза и всю волну.
   **K2** меняет режим одного семпла и 16 равных срезов.
   **PLAY** или **Прослушать запись** проигрывает текущие START–END.
   Повторное нажатие останавливает прослушивание.
6. **SAVE** сохраняет дубль на выбранную дорожку. Для занятого банка нужно второе
   SAVE, подтверждающее замену. **HOME** отменяет дубль и возвращает инструмент.

После сохранения 16 белых клавиш играют 16 срезов. Вне окна USB SAMPLE кнопка
REC записывает последовательность по обычным правилам SKIFF. Чтобы
редактировать сохранённый дубль, останови PLAY и нажми **Редактировать семпл**
на дорожке, которая играет нужный USR. На панели это **HOME + OCT−**.
Также можно открыть USB SAMPLE, выбрать другой банк и нажать EDIT.
Во время экрана USB SAMPLE синтез и секвенсор
приостановлены: их delay-буфер используется для нового семпла. Входной звук
можно услышать до и во время записи. **MASTER** регулирует громкость мониторинга.

Для 5+1 используй USR1 на T6; для 4+2 — USR1 и USR2 на разных дорожках SAMPLE.
Банки общие: замена USR1 меняет звук на всех дорожках с этим банком.
Семплы и проекты хранятся в localStorage этого адреса браузера. Перед закрытием
дай проекту несколько секунд тишины для автосохранения. Очистка данных браузера,
приватный режим или смена адреса/порта могут лишить доступа к сохранениям.
Для остановки браузерного аудиовхода нажми **Отключить источник**.

## Сборка

Для браузера не нужны JieLi SDK, Docker или WSL. Нужны Python 3.14+, Git,
Emscripten 4.0.21 и Node.js для тестов. В Windows используется локальный FriBiDi.

```powershell
python -m venv .tools/venv
.tools/venv/Scripts/python.exe -m pip install -r tools/browser-requirements.txt
.tools/venv/Scripts/python.exe tools/get_windows_fribidi.py
git clone --depth 1 https://github.com/emscripten-core/emsdk.git .tools/emsdk
.tools/venv/Scripts/python.exe .tools/emsdk/emsdk.py install 4.0.21
.tools/venv/Scripts/python.exe .tools/emsdk/emsdk.py activate 4.0.21
.tools/venv/Scripts/python.exe tools/build_browser.py
.tools/venv/Scripts/python.exe tools/test_hybrid.py --native build/native-hybrid31
```

Без нативной сборки опусти параметр `--native` и путь. В Linux/macOS достаточно
активировать Emscripten, установить зависимости Python и запустить
`python tools/build_browser.py`; Windows-скрипт FriBiDi не нужен.

Браузерная проверка с искусственным микрофоном: при запущенном сервере выполни
`npm --prefix web ci`, `node web/node_modules/playwright-core/cli.js install chromium`,
затем `npm --prefix web run test:browser`. Скриншоты сохраняются в `build/qa/`.
Браузерный сервер раздаёт только `build/` через loopback; MIDI, USB и Serial
Web API запрещены. Сам сервер не обращается к физическому FM1.
