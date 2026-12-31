# Receiver calibration / Калибровка приёмника

[English home](../README.md) · [На главную](../README.ru.md)

The radio owns its factory values. A profile stores two signed adjustments. The loader rejects an invalid profile and clears both adjustments. **Reset offsets** sets both to zero without modifying factory data. Save the zero profile if you need a file. Do not copy profiles between radios. The fingerprint detects different calibration contents and cannot establish a unique device identity.

У каждого экземпляра остаются свои заводские данные. В профиле хранятся две поправки со знаком. При неверном профиле модуль приёмника обнуляет обе поправки. **Сбросить поправки** возвращает исходные значения в редакторе. Если нужен файл, сохраните профиль с нулевыми поправками. Не переносите профили между рациями. Отпечаток различает содержимое калибровки и не гарантирует уникальность экземпляра.

| Setting / Параметр | Meaning / Действие |
| --- | --- |
| RX Hz | Added to the factory frequency correction. Both adjustment and sum must be within ±2500 Hz. The result must stay inside the receive band. / Прибавляется к заводской поправке. Сама поправка и сумма ограничены ±2500 Гц. Результат должен оставаться внутри диапазона. |
| RSSI dB | ±20 dB added to displayed dBm after factory compensation. A reading of −98 with +2 becomes −96 dBm. / ±20 дБ после заводской компенсации. Показание −98 при поправке +2 становится −96 дБм. |
| DAC, LNA, image rejection / Подстройка кварца, МШУ, подавление зеркального канала | Read only. No TX settings. / Только чтение. Параметры передачи не изменяются. |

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
