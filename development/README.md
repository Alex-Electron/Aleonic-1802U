# Aleonic 0.18.7 · development firmware

[Русский](#сборка-0187) · [Home](../README.md) · [Calibration](../docs/calibration.md)

This tree builds the Aleonic application, AM DSP extension, boot components, flash writer and a local Web Serial installer. This is a development snapshot. The independent firmware target lives under [firmware](../firmware). **No public firmware release or hardware acceptance is implied.**

## Supported inputs

Use a verified 4,194,304-byte dump of **your own DR-1802U**. The build recognizes two specific starting layouts by SHA-256, Night 1.2 with an unused profile area, or Aleonic 0.18.5 B31. The check covers the program and slot ranges. Matching a version string alone is insufficient. Stock units, unknown layouts, ACAL, CPS files and already upgraded radios are outside this installer’s scope. Do not install an intermediate firmware to try this build.

The legacy boot path, radio processor program and filters rely on the compatible base in the radio. This repository does not distribute that image or its source. The build extracts RF tables from the supplied image. It uses that unit’s oscillator trim, crystal correction, level offsets and the legacy 433 MHz image rejection entry. This build retains experimental frequency and power curves. Multi-unit RF performance, power-loss recovery and first installation through the browser are unverified. Transmission code is compiled in.

## Build from a clean checkout

On Debian 12 x86-64, install the cross toolchain and host tools. Linux users with a separate toolchain can set MIPS_ROOT to its usr directory. For macOS or Windows use a Debian Linux VM. Keep backups off shared runners.

```sh
sudo apt-get update
sudo apt-get install git ca-certificates python3 nodejs gcc-12-mipsel-linux-gnu libc6-dev-mipsel-cross binutils-mipsel-linux-gnu
git clone https://github.com/Alex-Electron/Aleonic-1802U.git
cd Aleonic-1802U
bash tests/build-development.sh
bash development/build.sh "/path/to/your/verified-backup.bin"
```

The first command after changing directory compiles using artificial data, checks all eight outputs and deletes them. It works without a radio or backup. The second runs the real build in a new private folder under `build/`. Substitute your own file path. Do not run with Python optimization enabled.

1. `prepare.cjs` validates the layout and NVRAM using the browser parser. It writes calibration and radio headers inside the private folder.
2. `compile.sh` builds MIPS code, packs the LCD and label sections, links both loader stages and records SHA-256 for the components. GCC 12 may report RWX load segments for the bare-metal memory layouts.
3. `package.py` simulates page programming and sector erasure, checks boundaries and creates `Aleonic-0.18.7.bin`. It contains the four-byte AL18 signature, the 32-byte SHA-256 of the uncompressed payload and a zlib-compressed JSON sector plan. **Never write this container or a component directly to flash.**
4. `verify.cjs` decodes that file, checks its digest, simulates it with the browser planner, compares protected ranges and ACAL, then embeds the verified payload in the matching local `web/index.html` bundle via `releases.js`. Check the package with `sha256sum -c SHA256SUMS` from the printed work directory. Copy the entire generated web directory if needed. The public website does not load arbitrary local builds.

Building never opens a serial port. A local install requires the exact source dump to match a new radio read and a separate confirmation. The checksum binds a build to content, not a unique physical device. Keep both backups and the build directory private. A different dump requires a new build. Do not flash without a tested recovery path.

## Сборка 0.18.7

В каталоге находятся исходники приложения Aleonic, расширения AM для радиопроцессора, загрузчика, установщика и упаковщика. Это версия для разработки. [Самостоятельная прошивка](../firmware) ещё в работе.

Для сборки собственного пакета нужна проверенная копия Flash **своей DR-1802U** размером 4 194 304 байта. Поддерживаются две точные разметки по SHA-256 — Night 1.2 с пустой областью профиля и Aleonic 0.18.5 B31. Заводская версия, уже установленная 0.18.7, неизвестная разметка, ACAL и CPS для этой операции не подходят. Не ставьте промежуточную прошивку ради проверки.

При запуске 0.18.7 использует существующую базу, программу радиопроцессора и фильтры. Чужой образ и его исходники в репозиторий не входят. Сборщик берёт таблицы, подстройку кварца, поправки уровня и значения подавления зеркального канала для 433 МГц из вашей копии. В коде остаются экспериментальные кривые мощности и частоты. Передача включена при компиляции. Первая установка через браузер, восстановление после потери питания и параметры на разных экземплярах ещё не проверены.

1. На Debian 12 x86-64 выполните команды из раздела **Build from a clean checkout** выше. На macOS и Windows подойдёт виртуальная машина с Debian. Для отдельного комплекта GCC укажите его каталог usr через MIPS_ROOT.
2. Команда `bash tests/build-development.sh` собирает все восемь компонентов на синтетических данных и удаляет их. Для этой проверки не нужны ни кабель, ни копия памяти.
3. Выполните `bash development/build.sh "/путь/к/своей/копии.bin"`. Сборщик проверит разметку и калибровки, сгенерирует заголовки, скомпилирует код, смоделирует стирание и запись, сравнит защищённые области и ACAL. Сборка не открывает порт рации.
4. В конце появится путь к новому каталогу внутри `build/`. Перейдите туда и выполните `sha256sum -c SHA256SUMS`. Файл `Aleonic-0.18.7.bin` — контейнер AL18 с планом записи по секторам. **Записывать его или отдельные компоненты напрямую во Flash нельзя.**
5. Сборщик уже встроил проверенный пакет в локальный комплект `web/`. Открывайте его `index.html`. При переносе копируйте весь каталог. Перед установкой нужна побайтово совпадающая свежая копия рации и отдельное подтверждение. Контрольная сумма различает данные, но не гарантирует уникальность устройства. При изменении копии нужна новая сборка. Сохраняйте копии и каталог сборки в тайне. Не прошивайте без проверенного восстановления.

## Source and notices / Исходники и лицензии

- Project code is under the [root MIT license](../LICENSE). The development speech tables use the included mbelib-neo AMBE constants under [GPL-2.0-or-later](speech/LICENSE), with [original ISC notice](speech/ISC.md). The combined development build includes these GPL components. Keep their source and notices with any redistribution. The input firmware is not included.
- The [Barlow font notice](firmware/app/ui/OFL.md) accompanies the packed glyphs. Generated glyphs, DSP coefficients and diagnostic speech frames are checked in as C data. The AM extension is compiled from [C source](bcpu/bcpu_am.c). The speech table generator reads the bundled header offline. The optional encoder table generator uses NumPy. Its output is included.
- Для кода проекта действует MIT. Для таблиц речи из mbelib-neo и шрифта Barlow действуют отдельные условия по ссылкам выше. Изображения чужих прошивок, индивидуальные калибровки и резервные копии в Git не входят.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
