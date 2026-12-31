# Release checklist / Условия выпуска

**No publication before the first approved build.** No version tags, public branches containing reference builds, Pages deployments or draft binaries before acceptance. The source branch must have a clean history. Never merge private research history.

**До одобрения первой сборки ничего не публикуем.** Это относится к тегам, исследовательским веткам, Pages и черновикам бинарников. Ветка исходников не должна содержать историю приватных исследований.

1. Audit startup, recovery, radio processor, calibration, filters, fonts, codecs, CPS, generated tables, linker maps and binary dependencies. The delivered firmware must use only project-owned implementations. Keep individual factory measurements in place. Do not require a preinstalled application or imported executable fragments.
2. Build from a clean checkout twice. Record toolchain, source revision, memory layout and matching SHA-256. A module file can never substitute for the complete image.
3. Check initial installation, rejected hardware, interrupted operations and recovery on the bench. Compare the entire Flash and all calibration data before and after. Demonstrate cold start and an upgrade without the legacy application.
4. Test reception, controls, audio, codeplug round trip, profile reset, low battery, charging, cable disconnect and repeated boot on more than one device. Record listener acceptance separately. Resolve every known defect.
5. Update VERSION, CHANGELOG.md, English and Russian guides and the evidence report. Require manual review of the release environment on GitHub before pushing a version tag. Tag only an approved commit as vX.Y.Z. Confirm download and hashes after publication. Never replace a released asset under an existing version.

Проверить происхождение всего кода, таблиц и ресурсов, повторяемость сборки, автономный холодный пуск, первую установку, прерванные операции, восстановление и обновление. Проверить не менее двух экземпляров, целостность калибровки, приём, звук, органы управления, CPS и сброс профиля. Закрыть все известные дефекты. Перед тегом обновить обе инструкции и журнал изменений, оформить отчёт и проверить ручное одобрение выпуска. После публикации проверить скачивание и суммы.

The release job requires a full image builder and a reviewed acceptance/vX.Y.Z.json record checked by tools/accept.py. Both are intentionally absent until the standalone target exists. A text scan supplements manual provenance review. It cannot prove ownership or absence of defects.
