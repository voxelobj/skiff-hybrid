# SKIFF Hybrid v2.7.2-hybrid.31

## English

Firmware release for the M-VAVE FM-1, based on Skiff v2.7.2 (`392c1df`).

- **USB MIC and USB audio routing.** The FM-1 can act as a USB host and record straight into the sampler from a compatible UAC1 microphone or a wireless microphone’s USB receiver through a powered USB hub. Select **AUDIO → SAMPLE IN → USB MIC** to use this experimental input. With **EXT USB** selected, you can take audio in from a computer or phone, send the FM-1’s main mix out for recording, or enable both directions. The **USB AUDIO** menu also lets you turn USB audio off.
- **New SONG mode.** The previous arranger has been replaced by a bank queue. Save up to four snapshots of all six tracks and arrange them in a sequence of up to 16 entries. Set each entry to 1, 2, 4 or 8 bars. Banks switch on the bar boundary.
- **Sampler and sample editing.** Record into USR1–USR3, monitor the input, trim on the waveform and audition the result. Use a bank as a single sample, split it into 16 equal slices, or record up to 16 individual pads. Press **HOME + OCT+** on a stopped SAMPLE track to open the sampler and **HOME + OCT−** to edit a saved sample.
- **Peak normalization.** The **NORM** setting adjusts the take’s playback gain toward a peak of −3 dBFS. You can switch it on or off while editing without changing the stored audio.
- **Live recording from the first bar.** Arm recording, then press **PLAY** to wait for a white key. The first white key you play starts the sequencer at the first bar and records that note on the first step.
- **Clear a sample bank.** In **USB SAMPLE**, select a USR bank, hold **OCT−** and tap **OCT+**. Press **SAVE** to confirm and free the bank for new recordings.
- **Drum-style grid for samples.** **SEQ → SAMPLE GRID** gives SAMPLE tracks eight lanes with 16 steps per page. Select and audition pads, enter hits and edit accents and velocity.
- **Browser emulator.** The WebAssembly build runs the same C sampler code, accepts audio from a file, audio input or browser tab, and saves projects and samples in the browser.

USB recording from a computer and phone was tested on a physical FM-1 in an earlier version. **USB MIC** still needs testing with a physical microphone and powered hub. The firmware and update loader use test USB identifiers [1209:0001](https://pid.codes/1209/0001/) and [1209:0002](https://pid.codes/1209/0002/) for local testing.

**Flash or update firmware at your own risk.** Back up your projects and samples before proceeding.

The release ZIP includes the ready-to-flash `.fwsc`, the Python installer, checksums and licenses. The `.fwsc` is also available as a separate download.

[Downloads](https://github.com/voxelobj/skiff-hybrid/releases/tag/v2.7.2-hybrid.31) · [Installation](https://voxelobj.github.io/skiff-hybrid/) · [FM-1 build and controls](NATIVE.md) · [Emulator](BROWSER.md)

## Русский

Релиз прошивки для M-VAVE FM-1 на основе Skiff v2.7.2 (`392c1df`).

- **USB MIC и маршрутизация USB-аудио.** FM-1 работает как USB-хост и может записывать прямо в семплер с совместимого USB-микрофона UAC1 или USB-приёмника радиомикрофона через хаб с внешним питанием. Этот экспериментальный вход включается в **AUDIO → SAMPLE IN → USB MIC**. В режиме **EXT USB** можно принимать звук с компьютера или телефона, отправлять мастер-микс FM-1 на запись или включить оба направления. В меню **USB AUDIO** можно также отключить USB-аудио.
- **Новый режим SONG.** Старый аранжировщик заменён очередью банков. Можно сохранить до четырёх снимков всех шести дорожек и собрать из них аранжировку длиной до 16 позиций. Для каждой позиции задаётся длительность 1, 2, 4 или 8 тактов. Банки переключаются на границе такта.
- **Семплер и редактирование семплов.** Записывайте в USR1–USR3, слушайте входной сигнал, обрезайте запись по волне и прослушивайте результат перед сохранением. В банк можно сохранить целый семпл, поделить его на 16 равных срезов или записать до 16 отдельных звуков на пэды. **HOME + OCT+** открывает семплер на остановленной дорожке SAMPLE, **HOME + OCT−** возвращает к редактированию сохранённого семпла.
- **Нормализация записи.** **NORM** регулирует громкость дубля при воспроизведении, стремясь к пику −3 dBFS. Нормализацию можно включать и выключать при редактировании, исходное аудио при этом сохраняется.
- **Живая запись с первого такта.** Включите запись и нажмите **PLAY**, чтобы перейти в режим ожидания. Первая сыгранная белая клавиша запускает секвенсор с начала первого такта и записывает ноту на первый шаг.
- **Очистка банка семплов.** В **USB SAMPLE** выберите банк USR, удерживайте **OCT−** и нажмите **OCT+**. Подтвердите очистку кнопкой **SAVE**, чтобы освободить банк для новых записей.
- **Драм-сетка для семплов.** **SEQ → SAMPLE GRID** добавляет дорожкам SAMPLE сетку на восемь линий по 16 шагов на страницу. В ней можно выбирать и прослушивать пэды, расставлять удары и редактировать акценты и силу нажатия.
- **Браузерный эмулятор.** WebAssembly использует тот же C-код семплера, принимает звук из файла, аудиовхода или вкладки и сохраняет проекты и семплы в браузере.

Запись с телефона и ПК проверена на физическом FM-1 в предыдущей версии. **USB MIC** ещё нужно проверить с реальным микрофоном и хабом с внешним питанием. Прошивка и загрузчик используют тестовые USB-идентификаторы [1209:0001](https://pid.codes/1209/0001/) и [1209:0002](https://pid.codes/1209/0002/) для локальных испытаний.

**Установка и обновление прошивки выполняются на ваш страх и риск.** Перед прошивкой сохраните резервную копию проектов и семплов.

В ZIP входят готовая прошивка `.fwsc`, установщик на Python, контрольные суммы и лицензии. Файл `.fwsc` также доступен отдельно.

[Скачать](https://github.com/voxelobj/skiff-hybrid/releases/tag/v2.7.2-hybrid.31) · [Установка](https://voxelobj.github.io/skiff-hybrid/) · [Сборка и управление FM-1](NATIVE.md) · [Эмулятор](BROWSER.md)
