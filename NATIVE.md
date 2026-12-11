<!-- SPDX-License-Identifier: GPL-3.0-only -->
# SKIFF Hybrid on the FM-1

[English](#english) · [Русский](#русский)

## English

SKIFF Hybrid adds computer-to-FM-1 USB audio, the **USB SAMPLE** screen, IMA ADPCM encoding and recording to the existing USR1–USR3 sample banks. The recorder lives in `firmware/src/sample_record.c`, `sample_record_store.c` and `ui_sample_record.c`. USB reception is in `usb_sample_rx.c`.

This build is `v2.7.2-hybrid.31`, based on Skiff commit `392c1dfab4d8d2700e0d24f1ef61cc071d2529ab`. It appears as **FM-1 Hybrid** over USB. Recording from a phone and computer worked on a physical FM-1 in an earlier build. **USB MIC** is experimental and still needs testing with a physical microphone and hub. The browser runs the same C code for controls, recording and storage with simulated USB and flash hardware.

### USB audio and recording

Hold and release **HOME**, then use **ALGORITHM** or **SELECT** to open **AUDIO**. Select **USB AUDIO** and change the mode with **K1** or **OCT− / OCT+**.

- **BOTH** enables audio in both directions and is the default.
- **EXT > FM1** lets a USB host send audio to the **USB SAMPLE** recorder.
- **FM1 > EXT** sends the FM-1 main mix to the USB host for recording.
- **OFF** disables USB audio. USB-MIDI remains available in all four USB audio modes.

Use **SAMPLE IN** to choose the recorder input.

- **EXT USB** takes audio from a phone or computer. Select **BOTH** or **EXT > FM1** in **USB AUDIO**, exit the menu with **HOME**, then select **FM-1 Hybrid** as the application's audio output. The USB device reconnects with the selected audio directions after you exit the menu.
- **USB MIC** takes audio from a wired USB microphone or a wireless microphone's USB receiver through one externally powered USB hub. The initial supported format is full-speed UAC1 PCM, 16-bit, mono or stereo, at 44.1 or 48 kHz. Open **USB SAMPLE** with **HOME + OCT+**, wait for **USB MIC READY**, check the level and press **REC**. USB audio and MIDI to a computer are suspended while the FM-1 hosts the microphone. Select **EXT USB** and exit the menu to restore the previous USB audio profile. The FM-1 starts in **EXT USB** mode after power-on.

If the microphone connection fails temporarily, the FM-1 retries once and displays **RECONNECTING USB MIC**. If it receives an invalid descriptor header, it also resets the bus and tries assigning the address before reading the descriptor again. **USB EP0 SETUP FAILED**, **USB EP0 DATA FAILED** and **USB EP0 STATUS FAILED** identify the phase of the first request. **USB EP0 BAD LENGTH** means the controller reported an oversized packet. Errors during address assignment, configuration reads and stream setup are reported separately. The address or descriptor error includes the EP0 stage or the number of bytes received. **USB NO BUS FRAMES** means the frame counter stopped advancing after setup. **USB MIC NO AUDIO** means frames are arriving and the sampler is still waiting for a usable audio packet.

1. Stop playback, select a SAMPLE track and open **HOME**. Hold **HOME** and press **OCT+** to open **USB SAMPLE**.
2. Use **K1** to select USR1–USR3, **K2** to set the sample rate and **K3** to choose a single sample or 16 slices. **K4** toggles **NORM** for new takes. It starts on by default. **REC** starts and stops recording. Saving requires a take with recorded audio.
3. In the waveform view, use **K3 / K4** to move **START / END**. A white key selects and auditions a slice. **EDIT** returns to the full sample's boundaries. Hold **OCT+** to move faster. **OCT−** switches between a slice close-up and the full waveform. **K2** switches between a single sample and 16 equal slices.
4. Press **PLAY** to audition the selected range or slice. Press it again to stop. **FX** toggles **NORM** for the current take. Normalization adjusts playback gain toward a peak of −3 dBFS, with up to +24 dB of gain. The original take and all 16 slices share a gain value that is stored separately from the audio and applied during audition and playback.
5. Press **SAVE** to write the bank. Press **SAVE** again to confirm replacing an occupied bank, or press **HOME** to cancel the take. After saving, the FM-1 returns to **HOME** and assigns the bank to the selected track while preserving its step pattern.
6. Play the sample on the keys. C4 plays a whole sample at its original pitch. In slice mode, each of the 16 white keys plays a slice. Outside **USB SAMPLE**, **REC** controls sequencer recording as usual.

To edit the trim of a saved sample, stop playback and press **HOME + OCT−** on the track using that USR bank. To select another bank, open **USB SAMPLE** with **HOME + OCT+**, choose the bank and press **EDIT**. A single-sample or slice recording retains its original audio so you can move its trim markers after restarting.

#### Record individual pads

In **HOME + OCT+**, select USR1–USR3 with **K1** and turn **K3** to **USB PADS**. Use an empty bank for a new pad set. An existing pad bank opens in this mode automatically. **K2** sets the new take's sample rate and **K4** sets normalization.

1. Select a pad with a white key. Press **REC** to start and stop recording.
2. In the trim screen, **K3 / K4** move the markers, **PLAY** auditions the take and **SAVE** writes the selected pad and returns to the grid. **SEL** zooms to the range between **START** and **END**. Press it again when the range fills the display to see the full waveform. Saving keeps the selected range to free space for other pads. To reclaim space in an existing set, open each trimmed pad and press **SAVE**.
3. Press an occupied pad to select and audition it. **REC** starts a new take on that pad, **SAVE** replaces the previous one and **EDIT** returns to the grid without saving the current take.

A bank holds up to 16 individual sounds. They share about 7.38 seconds at 22,050 Hz, 14.77 seconds at 11,025 Hz or 22.15 seconds at 7,350 Hz. Pads in the same bank can use different sample rates. The grid marks occupied pads, and the available time for the selected pad appears above the level meter.

To clear an entire bank, open the recorder with **HOME + OCT+** and select the USR bank with **K1**. At **CLEAR BANK: HOLD OCT-, TAP OCT+**, hold **OCT−** and press **OCT+**. Check the bank number and press **SAVE** to clear it or **EDIT** to cancel. The empty bank can then record in any mode.

#### SAMPLE step grid

On a SAMPLE track, open the sixth SEQ page, **SAMPLE GRID**. It has eight lanes and 16 steps per page. The first eight black keys select and audition pads 1–8 and the white keys toggle steps for the selected lane. The ninth black key opens accent editing. The tenth and eleventh black keys page through the steps. **K1–K4** set **LANE**, **HIT**, **ACC** and **VELOCITY**, as on the DRUM grid. For single samples and factory banks, the lanes play the first eight white notes from F3.

Recording starts with playback stopped. The synth engines pause while **USB SAMPLE** uses the delay buffer, which is cleared when you exit. Takes are stored as 4-bit mono IMA ADPCM. USB audio from the computer is 16-bit stereo PCM at 44.1 kHz. The FM-1 main mix can still stream to a computer at 44.1 or 48 kHz. You can monitor the input on the speaker or headphones before and during recording. **MASTER** controls the monitoring level, and the sampler captures the input signal. In the trim screen, sound plays when you audition the take. The two factory loops, BREAK and FUNK, are stored at 16 kHz to fit the firmware slot.

### Sequencer and projects

On **HOME**, **REC** arms live recording. With recording armed, press **PLAY** to stop the playhead and wait for the **WHITE KEY STARTS RECORDING** prompt. Play a white key to start from the beginning and record that note on the first step. Press **PLAY** again to cancel waiting. Key-triggered recording uses the internal clock and skips the count-in.

The new **SONG** switches between four snapshots of all six tracks at bar boundaries. A snapshot contains steps, automation, instruments, sample assignments, mixer settings, mutes and tempo. Banks 1–4 use project slots A–D. USR1–USR3 are shared, so replacing USR1 changes it in every bank that uses it.

1. From **HOME**, press **SAVE**. In **BANKS**, select a bank with **K1** and press **OCT+**. For an occupied bank, press **OCT+** again to confirm replacing it or **OCT−** to cancel. With playback stopped, **EDIT** loads the selected bank.
2. In **BANKS**, use **K3** to set the default length for new entries to 1, 2, 4 or 8 bars. It starts at 4 bars.
3. Open **SONG** through **SEQ**. **K2** or **SELECT** moves the cursor. **K4** changes the bank number or appends a bank in the final empty cell. The first four white keys insert a bank at the cursor. **OCT− / OCT+** move an entry and **EDIT** deletes it. With playback stopped, **K3** changes that entry's length. Entries using the same bank can have different lengths. Length follows the entry when it moves and stays with it when you change its bank.
4. Queue up to 16 entries. **1B / 2B / 4B / 8B** show how many bars play before switching. Use **1B** to play a 16-step pattern at sixteenth-note resolution once. Older queues keep the previously configured bank duration for each entry.
5. Turn **K1** right and press **PLAY** to loop the queue. The current entry is highlighted. Turn **K1** left to continue playing the current bank in normal mode. The queue and lengths reload at power-on with **SONG OFF**. Empty or unavailable banks show **SKIP**. Playback starts at the first available bank and skips unavailable entries.

The new SONG replaces the previous Skiff arranger. Saved projects retain older song data. Step editing and manual pattern launching through **PERFORM** are available in normal mode.

### Sample storage

Takes stay in RAM until you press **SAVE**. Pressing **HOME** keeps the previous bank. Saving erases the selected 80 KiB USR bank, writes and verifies its data against RAM, then writes the FSMP header last. Recording writes are confined to the selected USR bank. A faulty USB packet makes the take unsavable. If flash writing stops before the header is written, the incomplete take stays unpublished. Sample banks are shared across tracks.

### Build the FM-1 firmware

`tools/build_native.ps1` uses the official JieLi 2.5.3 Windows compiler (clang 4.0.1), extracted to `.tools/jieli-win/C$/JL`, and three AC79 SDK files from `.tools/ac79`. The build verifies their SHA-256 hashes using `tools/build.py`. Set `JIELI_TOOLCHAIN` and `AC79_SDK` to use other locations. Set up Python as described in [BROWSER.md](BROWSER.md#build-the-emulator).

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_native.ps1 -OutputDirectory build/native-hybrid31
.tools/venv/Scripts/python.exe tools/test_hybrid.py --native build/native-hybrid31
```

The build produces `felucca.fwsc`, `felucca.bin`, `felucca.elf` and `loader/ota.bin` in `build/native-hybrid31/`. The target budget is written to `build/native-hybrid31/target-budget.log` and the Windows build log to `build/native-build.log`. On Linux, use `build.sh`. Set `FELUCCA_SAMPLER=0` to build without the Hybrid extension for comparison, or use `-Baseline` on Windows to build into `build/native-baseline/`.

The official [JieLi Windows toolchain archive](https://pkgman.jieliapp.com/s/win-toolchain) is an Inno Setup installer that can be extracted with `innoextract`. Use tag `AC79NN_SDK_V1.2.1_2023-12-13` of the official JieLi AC79 SDK on Gitee. The required paths are `cpu/wl82/tools/uboot.boot`, `cpu/wl82/tools/cfg_tool.bin` and `cpu/wl82/tools/cfg/eq_cfg_hw.bin`. USB register definitions were checked against the Felucca BSP. See [LICENSING.md](LICENSING.md) for attribution and license terms.

## Русский

Ветка добавляет **USB Audio OUT с компьютера в FM1**, экран **USB SAMPLE**,
кодирование IMA ADPCM и сохранение в штатные USR1–USR3. Код записи находится
в `firmware/src/sample_record.c`, `sample_record_store.c`,
`ui_sample_record.c`, а USB-приёмник — в `usb_sample_rx.c`.
SKIFF взят с commit `392c1dfab4d8d2700e0d24f1ef61cc071d2529ab`.
Номер версии этой сборки — `v2.7.2-hybrid.31`. USB-имя — **FM-1 Hybrid**.

Запись с телефона и ПК проверена пользователем на физическом FM1 в предыдущей версии.
Режим USB MIC экспериментальный. Для него ещё нужна проверка с реальным микрофоном и хабом.
Браузер исполняет тот же C-код управления / записи / сохранения, но заменяет
контроллер USB и флеш-память моделями. Это не проверка электрического устройства.

### Управление на устройстве

Удерживай и отпусти **HOME**, ручкой **ALGORITHM** или **SELECT** открой вкладку
**AUDIO** и выбери **USB AUDIO**. **K1** или **OCT− / OCT+** меняют режим.

- **BOTH** — компьютер видит оба направления. Это режим по умолчанию.
- **EXT > FM1** — внешний USB-хост отправляет звук на FM1 для записи в **USB SAMPLE**.
- **FM1 > EXT** — внешний USB-хост получает мастер FM1 для записи, как в обычном SKIFF.
- **OFF** — USB-аудио отключено. USB-MIDI доступен во всех режимах.

Соседний пункт **SAMPLE IN** выбирает источник записи.

- **EXT USB** — звук с телефона или ПК. Для этого источника в **USB AUDIO**
  выбирай **BOTH** или **EXT > FM1**.
- **USB MIC** — приёмник радиомикрофона или проводной USB-микрофон через один
  USB-хаб с внешним питанием. Начальный формат поддержки — UAC1 full-speed,
  PCM 16 бит, 44,1 или 48 кГц, моно или стерео. Открой **USB SAMPLE** по
  **HOME + OCT+**, дождись **USB MIC READY**, проверь уровень и нажми **REC**.
  Пока FM1 управляет микрофоном, USB-аудио и USB-MIDI для ПК недоступны.
  Выбери **EXT USB** и закрой меню, чтобы вернуть прежний профиль **USB AUDIO**.
  При включении FM1 всегда начинает с **EXT USB**.

При временном сбое прямого подключения FM1 один раз перезапускает USB-хост.
Во время повтора экран показывает **RECONNECTING USB MIC**.
При неверном заголовке FM1 также пробует назначить адрес до чтения дескриптора,
после отдельного сброса шины.
Если **USB MIC READY** не появляется, экран показывает этап сбоя. **USB EP0 SETUP FAILED**,
**USB EP0 DATA FAILED** и **USB EP0 STATUS FAILED** указывают фазу первого запроса.
**USB EP0 BAD LENGTH** означает, что контроллер сообщил размер пакета больше допустимого.
Ошибки адреса, чтения конфигурации и настройки потока показаны отдельно. Под ошибкой
адреса или дескриптора указан этап запроса EP0 либо число полученных байтов.
**USB NO BUS FRAMES** означает, что после настройки не менялся счётчик кадров USB.
При **USB MIC NO AUDIO** кадры USB идут, но семплер ещё не получил подходящий аудиопакет.

После выхода из меню по **HOME** FM1 переподключается по USB и показывает
компьютеру выбранные входы и выходы. Для семплирования выбери **EXT > FM1** или
**BOTH**, а в настройках звука компьютера назначь **FM-1 Hybrid** устройством
**вывода** нужного приложения. Передаваемый звук идёт в семплер.

1. Останови PLAY, выбери дорожку с движком SAMPLE, открой HOME.
2. Удерживай HOME и нажми OCT+. Откроется USB SAMPLE.
3. KNOB 1 выбирает USR1–USR3, KNOB 2 — частоту, KNOB 3 — один семпл или 16 срезов.
   KNOB 4 включает или выключает **NORM** для новых записей. По умолчанию **ON**.
   REC начинает и останавливает запись USB-звука. Пустой дубль не сохраняется.
4. После записи KNOB 3 и 4 двигают START и END на волне. Белая клавиша выбирает
   и сразу проигрывает свой срез. EDIT возвращает к границам всего семпла.
   Удерживай OCT+ для быстрого хода.
   OCT− переключает крупный план среза и всю волну.
   KNOB 2 переключает один семпл и 16 равных срезов.
   PLAY проигрывает текущие START–END целиком или выбранный срез.
   Повторное PLAY останавливает прослушивание. Перед прослушиванием SAVE не нужен.
   **FX** переключает **NORM** для текущего дубля. Нормализация поднимает тихие
   записи и ослабляет громкие до целевого пика −3 dBFS с усилением до +24 дБ.
   Коэффициент общий для всего исходного дубля и всех 16 срезов. Он сохраняется
   отдельно от аудио и применяется при прослушивании и воспроизведении.
5. SAVE записывает банк. Второй SAVE подтверждает перезапись занятого банка.
   HOME отменяет дубль. После успешного сохранения инструмент возвращается на HOME,
   а выбранный трек использует записанный банк. Его рисунок шагов сохраняется.
6. Играй семпл на клавишах. Исходная высота целого семпла — C4, срезы
   распределены по 16 белым клавишам. REC вне окна USB SAMPLE работает как в SKIFF.

Чтобы поправить сохранённые границы, останови PLAY и нажми HOME + OCT− на
дорожке с нужным USR. Чтобы загрузить другой банк, открой USB SAMPLE через
HOME + OCT+, выбери банк и нажми EDIT. Исходное аудио остаётся в банке,
поэтому обрезку можно передвинуть и после перезапуска.

#### Независимые записи на пэдах

В **HOME + OCT+** выбери **USR1–USR3** ручкой **K1** и поверни **K3** до
**USB PADS**. Для нового набора нужен пустой USR. Уже созданный набор открывается
в этом режиме автоматически. **K2** задаёт частоту нового дубля, **K4** управляет
нормализацией.

1. Нажми нужную белую клавишу, затем **REC** для начала и остановки записи.
2. В окне обрезки **K3/K4** двигают границы, **PLAY** прослушивает, **SAVE**
   сохраняет выбранный пэд и возвращает сетку. Можно сразу выбрать следующую
   клавишу и записать другой звук в этот же USR. **SEL** приближает область
   между START и END. Повторное нажатие при подогнанных границах показывает
   всю волну. После **SAVE** остаётся только участок между START и END.
   Он занимает всю ширину при открытии, а место за его пределами доступно для записи.
   Чтобы освободить место в старом наборе, открой каждый обрезанный пэд и нажми **SAVE**.
3. Нажатие занятого пэда выбирает и проигрывает его. **REC** начинает новый
   дубль на этой клавише, **SAVE** заменяет предыдущий. **EDIT** возвращает
   сетку без сохранения текущего дубля.

В каждом банке до 16 независимых звуков. Весь USR делит один объём памяти,
примерно 7,38 с на 22 050 Гц, 14,77 с на 11 025 Гц или 22,15 с на 7 350 Гц.
Пэды с разной частотой могут лежать в одном наборе. Сетка отмечает занятые
клавиши, а над индикатором уровня показано доступное время для выбранного пэда.

Чтобы очистить весь банк, открой окно записи через **HOME + OCT+** и выбери
**USR1–USR3** ручкой **K1**. Под доступным временем записи появится подсказка
**CLEAR BANK: HOLD OCT-, TAP OCT+**. Удерживай **OCT−** и нажми **OCT+**. Проверь номер
банка на экране, затем нажми **SAVE** для удаления или **EDIT** для отмены.
После очистки в этот же банк можно писать в любом режиме.

#### Сетка шагов для SAMPLE

У любой дорожки SAMPLE шестая страница **SEQ → SAMPLE GRID** открывает сетку
из 8 линий по 16 шагов. Первые восемь чёрных клавиш выбирают и прослушивают пэды
1–8, белые включают шаги выбранной линии. Девятая чёрная клавиша включает
редактирование акцентов, десятая и одиннадцатая листают группы шагов.
**K1–K4** управляют **LANE**, **HIT**, **ACC** и **VELOCITY**, как на сетке DRUM.
Для целого семпла и заводских наборов линии играют первые восемь белых нот от F3.

Шесть дорожек, штатные синтезаторы и эффекты сохранены. Запись доступна при
остановленном транспорте. Во время экрана записи синтез приостановлен;
RAM delay-буфера временно используется для семпла и очищается при выходе.
Дубль: моно IMA ADPCM, 4 бита. До 7,38 с на банк при 22 050 Гц, до 14,77 с
при 11 025 Гц и до 22,15 с при 7 350 Гц.
USB-вход: 16-битный стерео PCM 44100 Гц. USB-выход SKIFF в компьютер сохраняет
свои частоты 44100 / 48000 Гц. В окне **USB SAMPLE** вход слышен через динамик
и наушники FM1 до и во время записи. **MASTER** регулирует громкость мониторинга,
в сам семпл записывается входной сигнал. В окне обрезки звук идёт по команде прослушивания.
Два встроенных лупа BREAK и FUNK хранятся при 16 кГц, чтобы сборка поместилась
в штатный слот.

### Секвенсор и проекты

На **HOME** обычный **REC** запускает живую запись, как раньше. Нажми **PLAY**
с включённой записью, чтобы остановить плейхед и перейти в ожидание белой
клавиши. Появится **WHITE KEY STARTS RECORDING**. Клавиша запускает секвенсор
с начала и записывается на первый сыгранный шаг. Повторный **PLAY** отменяет
ожидание. Запуск с клавиши использует внутренний клок и пропускает отсчёт.

Новый **SONG** переключает четыре снимка всех шести дорожек на границе такта.
В снимок входят шаги, автоматизация, инструменты, назначения семплов,
микшер, мьюты и темп. Банки 1–4 используют слоты проектов A–D. Записи USR1–3
общие. Если заменить аудио в USR1, новый звук услышат все банки с USR1.

1. Из HOME нажми **SAVE**. В **BANKS** выбери номер ручкой **K1**, затем нажми
   **OCT+**. Если банк занят, второй **OCT+** подтверждает замену, **OCT−**
   отменяет её. **EDIT** загружает выбранный банк при остановленном PLAY.
2. В **BANKS** ручка **K3** задаёт длительность для новых вставок банка в очередь.
   Доступны 1, 2, 4 или 8 тактов. Начальная длительность — 4 такта.
3. Листай **SEQ** до **SONG**. **K2** или **SELECT** передвигает курсор.
   **K4** меняет номер банка или добавляет банк в пустую ячейку в конце.
   Первые четыре белые клавиши вставляют банк в позицию курсора. **OCT− / OCT+**
   передвигают выбранную запись в очереди, **EDIT** удаляет её. При остановленном
   PLAY ручка **K3** меняет длительность выбранной ячейки. Две позиции с одним
   номером банка могут играть разное число тактов. Длительность переносится
   вместе с ячейкой и сохраняется при замене номера ручкой **K4**.
   **1B / 2B / 4B / 8B** означают число тактов до переключения. Чтобы паттерн
   из 16 шагов при делении 1/16 сыграл один раз, выбери **1B**.
   В очереди до 16 записей, номера можно повторять. В очередях из старых версий
   каждая ячейка получает прежнюю длительность своего банка.
4. Поверни **K1** вправо и нажми **PLAY**. Очередь идёт по кругу. Текущая
   запись подсвечена. Поворот **K1** влево оставляет текущий банк играть
   в обычном режиме. После включения FM1 очередь и длительности загружаются,
   режим стартует с **SONG OFF**. Пустые и недоступные банки отмечены **SKIP**.
   PLAY пропускает их и запускает первый доступный банк.

Старый аранжировщик SKIFF отключён. Данные старых песен остаются в формате
проекта. Обычное редактирование шагов и ручной запуск паттернов через PERFORM
доступны в обычном режиме.

### Хранение

До SAVE запись находится в RAM. HOME сохраняет прежний банк. SAVE стирает только
выбранные 80 КиБ USR, пишет данные, сверяет их с RAM, затем публикует заголовок FSMP
последним. Код записи не пишет в загрузчик, проекты, пресеты и банки паттернов.
Ошибочный USB-пакет делает дубль несохраняемым; прерванная запись флеш до заголовка
не публикует повреждённый семпл. Банки общие для дорожек.

### Нативная сборка в этом проекте

`tools/build_native.ps1` использует официальный Windows-компилятор JieLi 2.5.3
(clang 4.0.1), извлечённый без установки в `.tools/jieli-win/C$/JL`, и три файла
AC79 SDK из `.tools/ac79`. Их SHA256 проверяются по исходному build.py.
Переменные `JIELI_TOOLCHAIN` и `AC79_SDK` позволяют указать свои каталоги.
Требуется окружение Python из BROWSER.md.

```powershell
powershell -ExecutionPolicy Bypass -File tools/build_native.ps1 -OutputDirectory build/native-hybrid31
.tools/venv/Scripts/python.exe tools/test_hybrid.py --native build/native-hybrid31
```

Результат: `build/native-hybrid31/felucca.fwsc`, `felucca.bin`, `felucca.elf` и `loader/ota.bin`.
`build/native-hybrid31/target-budget.log` и `build/native-build.log` сохраняют результаты
проверок текущей сборки. В обычном Linux-процессе можно использовать исходный
`build.sh`; переменная `FELUCCA_SAMPLER=0` отключает новое расширение для сравнения.
Windows-скрипт с `-Baseline` делает такую сборку в `build/native-baseline/`.

Официальный Windows toolchain: <https://pkgman.jieliapp.com/s/win-toolchain>.
Его Inno Setup архив извлечён innoextract в папку проекта. SDK — тег
`AC79NN_SDK_V1.2.1_2023-12-13` официального репозитория JieLi на Gitee;
нужны `cpu/wl82/tools/uboot.boot`, `cfg_tool.bin`, `cfg/eq_cfg_hw.bin`.
USB-регистры сверены с Felucca BSP; атрибуция и лицензия — в LICENSING.md.
