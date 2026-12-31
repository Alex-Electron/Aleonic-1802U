# Receiver calibration / Калибровка приёмника

[English home](../README.md) · [На главную](../README.ru.md)

The radio owns its factory values. A profile stores two signed adjustments. The loader rejects an invalid profile and clears both adjustments. **Reset offsets** sets both to zero without modifying factory data. Save the zero profile if you need a file. Do not copy profiles between radios. The fingerprint detects different calibration contents and cannot establish a unique device identity.

У каждого экземпляра остаются свои заводские данные. В профиле хранятся две поправки со знаком. При неверном профиле модуль приёмника обнуляет обе поправки. **Сбросить поправки** возвращает исходные значения в редакторе. Если нужен файл, сохраните профиль с нулевыми поправками. Не переносите профили между рациями. Отпечаток различает содержимое калибровки и не гарантирует уникальность экземпляра.

| Setting / Параметр | Meaning / Действие |
| --- | --- |
| RX Hz | Added to the factory frequency correction. Both adjustment and sum must be within ±2500 Hz. The result must stay inside the receive band. / Прибавляется к заводской поправке. Сама поправка и сумма ограничены ±2500 Гц. Результат должен оставаться внутри диапазона. |
| RSSI dB | ±20 dB added to displayed dBm after factory compensation. A reading of −98 with +2 becomes −96 dBm. / ±20 дБ после заводской компенсации. Показание −98 при поправке +2 становится −96 дБм. |
| DAC, LNA, image rejection / Подстройка кварца, МШУ, подавление зеркального канала | Read only. No TX settings. / Только чтение. Параметры передачи не изменяются. |

## ACAL · Calibration backup / Копия калибровок

**Калибровка → Считать калибровки**. После READY выключите рацию на три секунды и включите. Приложение дважды считывает последние 96 секторов Flash, сравнивает их и проверяет страницы NVRAM. Нажмите **Сохранить копию калибровок → Проверить сохранённый файл**. Выберите загруженный ACAL и дождитесь сообщения о совпадении. Те же данные можно извлечь из своей копии Flash размером 4 МиБ. В этом случае файл отражает момент создания копии.

**Calibration → Read calibration**. At READY switch off for three seconds and turn on again. The app reads the last 96 flash sectors twice, compares them and validates NVRAM pages. Click **Save calibration backup → Verify saved file** and choose the downloaded ACAL. Wait for a match. Extraction from a 4 MiB dump uses the values at the time of that backup.

| Offset | ACAL v1 · 8,292 bytes |
| --- | --- |
| 0 | ASCII ACAL |
| 4 | u32 little-endian version 1 |
| 8 | 8,192 bytes from NVRAM file 2 in logical order |
| 8200 | 88 bytes from Flash 0x3ff008 through 0x3ff05f |
| 8288 | u32 little-endian CRC of the preceding bytes, same convention as ARX1 |

ACAL covers the recognized tuning data and image rejection table. Keep the complete flash backup for recovery. No on-device restoration. Never publish a backup.

ACAL содержит распознанные параметры настройки и таблицу подавления зеркального канала. Сохраните также полную копию Flash для восстановления. Запись ACAL в рацию пока не реализована. Не публикуйте копии.

## File format / Формат ARX1

16 bytes, little-endian. The checksum uses reflected CRC-32 with polynomial 0xedb88320, initial value zero and no final XOR. This detects accidental damage. It does not authenticate a source.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | char[4] | ARX1 |
| 4 | u32 | CRC of the 8192 tuning bytes followed by 88 bytes at Flash offset 0x3ff008 |
| 8 | i16 | RX Hz |
| 10 | i16 | RSSI dB |
| 12 | u32 | CRC of bytes 0 through 11 |

16 байт, младший байт первым. CRC выявляет случайное повреждение. Отпечаток вычисляется по 8192 байтам настроек и 88 байтам с адреса 0x3ff008. Последние четыре байта проверяют первые двенадцать.

The file reader checks pages, duplicate records, tuning signatures and bounds. It cannot certify RF performance, authenticity or the analog calibration itself. The UI exports a profile. No on-device persistence or RF acceptance yet.

Модуль проверяет страницы, дубликаты записей, сигнатуры и границы. Он не подтверждает точность аналоговой калибровки. Интерфейс сохраняет профиль на компьютере. Хранение в рации и проверка на реальном сигнале ещё впереди.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
