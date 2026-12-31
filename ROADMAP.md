# Aleonic roadmap / План

**Current priority** — Build, install, cold boot, update and recover Aleonic without Night, stock firmware or a saved firmware image. Preserve each radio’s factory calibration in place. The independent SRAM test covers only an early part of this work.

**Сейчас в приоритете** — сборка, первая установка, холодный старт, обновление и восстановление Aleonic без Night, стоковой прошивки и заранее сохранённого образа. Заводскую калибровку каждой рации сохраняем на её месте. Автономный тест в SRAM проверяет только начальный этап.

- [x] Host P25 Phase 1 framing and rejection tests. Синхронизация, проверка NID и отрицательные тесты.
- [x] Read-only factory RX values, independent adjustment record and local editor. Чтение калибровки, отдельный профиль и локальный редактор.
- [x] SRAM-only emulated entry, factory RX parsing and computed PLL words. Старт в SRAM в эмуляторе, чтение заводских данных и расчёт слов синтезатора.
- [ ] Independent reset entry, clocks, PSRAM, watchdog, display and USB recovery. Собственный старт, тактирование, память, сторожевой таймер, экран и восстановление.
- [ ] Own radio processor program, filters and drivers. Replace every embedded reference constant from another unit with a validated hardware setting. Собственное радиоядро, фильтры и драйверы. Убрать все настройки, привязанные к конкретному экземпляру.
- [ ] Integrate per-unit calibration on multiple boards. Store optional corrections separately. Проверить на нескольких рациях и хранить поправки отдельно.
- [ ] FM, DMR and clear P25 receive audio with project-owned codecs. Check the first and last audio blocks after a mode switch. Собственный тракт приёма и декодирования, проверка начала и конца речи при смене режима.
- [x] Experimental Web Serial backup, package checks and CPS editing. Экспериментальная работа с кабелем, резервные копии, проверки пакета и редактор CPS.
- [ ] Independent CPS, online installer, recovery, upgrade and rollback. Собственные CPS, веб-установщик, восстановление, обновление и откат.
- [ ] Complete the [release checklist](docs/release.md). Закрыть условия первого выпуска.

## DMR RX COMP · Two knees / Два колена

- [ ] Give each knee its own threshold, ratio and transition width. Keep ALC unchanged and let users reproduce the current single-knee response.
  Для каждого колена отдельно настраивать порог, коэффициент компрессии и ширину плавного перехода. Сохранить режим ALC и возможность повторить текущую характеристику с одним коленом.
- [ ] Highlight the selected knee and redraw the curve as the dial turns. Use the same transfer function for the graph and audio.
  Выделять выбранное колено и обновлять график при вращении энкодера. Использовать одну функцию для графика и обработки звука.
- [ ] Sweep input levels across both thresholds, including closely spaced knees. Check for jumps and compare the graph with settled audio levels. Listen to quiet and loud DMR speech on the radio.
  Проверить плавность при проходе через оба порога, в том числе при близких настройках. Сравнить график с выходным уровнем после стабилизации. На рации прослушать тихую и громкую речь DMR.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
