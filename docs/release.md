# Release checklist / Условия выпуска

**The application preview and source are public.** Publish firmware, tags and binary assets only after acceptance. Never merge private research history. Deploy only the reviewed web directory to Pages.

**Приложение и каркас проекта открыты.** Теги, бинарники и выпуски прошивки публикуем после приёмки. Не переносим историю приватных исследований. На Pages попадает только проверенный каталог web.

**Night independence is mandatory for the first release.** From a clean checkout, build without a device dump, install directly on a supported factory radio, then demonstrate cold boot, reception, update and recovery without Night. Inspect the final flash map for leftover stock or Night programs and tables. Preserve the radio's individual settings and calibration. The SRAM diagnostic covers only startup in an emulator, factory data parsing and synthesizer arithmetic.

**Первый релиз возможен только без Night.** Собрать из чистого клона без дампа, установить напрямую на поддерживаемую заводскую рацию, проверить холодный старт, приём, обновление и восстановление без Night. Проверить карту памяти на оставшийся код или таблицы стока и Night. Индивидуальные настройки и калибровки сохранить. Запуск в эмуляторе доказывает только работу старта в SRAM, чтения калибровок и расчёта частоты.

1. Audit startup, recovery, radio processor, calibration, filters, fonts, codecs, CPS, generated tables, linker maps and binary dependencies. The delivered firmware must use only project-owned implementations. Keep individual factory measurements in place. Do not require a preinstalled application or imported executable fragments.
2. Build from a clean checkout twice. Record toolchain, source revision, memory layout and matching SHA-256. A module file can never substitute for the complete image.
3. Check initial installation, rejected hardware, interrupted operations and recovery on the bench. Compare the entire Flash and all calibration data before and after. Demonstrate cold start and an upgrade without the legacy application.
4. Test reception, controls, audio, codeplug round trip, profile reset, low battery, charging, cable disconnect and repeated boot on more than one device. Record listener acceptance separately. Resolve every known defect.
5. Update VERSION, CHANGELOG.md, English and Russian guides and the evidence report. Require manual review of the release environment on GitHub before pushing a version tag. Tag only an approved commit as vX.Y.Z. Confirm download and hashes after publication. Never replace a released asset under an existing version.

Проверить происхождение всего кода, таблиц и ресурсов, повторяемость сборки, автономный холодный пуск, первую установку, прерванные операции, восстановление и обновление. Проверить не менее двух экземпляров, целостность калибровки, приём, звук, органы управления, CPS и сброс профиля. Закрыть все известные дефекты. Перед тегом обновить обе инструкции и журнал изменений, оформить отчёт и проверить ручное одобрение выпуска. После публикации проверить скачивание и суммы.

Include the test procedure, devices with anonymized identifiers, measurements, before/after comparison and results in `acceptance/vX.Y.Z.md`. Bind it to the JSON record via `evidence_sha256`. Reviewers must explicitly attest `no_night_build`, `no_night_install`, `no_night_runtime`, `no_night_recovery` and `no_legacy_payload`. These attestations require human review. CI rejects AL18 containers and excludes the development tree from release builds and source archives.

В отчёте `acceptance/vX.Y.Z.md` укажите методику, обезличенные данные раций, замеры, сравнение до и после и результаты. В JSON укажите SHA-256 отчёта и подтвердите пять перечисленных выше условий. Содержание проверяет человек. CI отклоняет контейнеры AL18 и исключает каталог разработки из сборки и архива релиза.

CI extracts Aleonic-source.zip in two fresh directories. Each copy must build with `bash build-release.sh` without Git metadata. The two dist/Aleonic.bin files must match byte for byte and the result must match the hardware report.

CI распаковывает Aleonic-source.zip в два чистых каталога. В каждом из них команда `bash build-release.sh` должна работать без истории Git. Оба файла dist/Aleonic.bin должны совпасть побайтно, а их SHA-256 должен совпасть с отчётом об испытаниях на рациях.

The release job requires a full image builder and a reviewed acceptance/vX.Y.Z.json record checked by tools/accept.py. Both are intentionally absent until the standalone target exists. A text scan supplements manual provenance review. It cannot prove ownership or absence of defects.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
