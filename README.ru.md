# Aleonic

[English](README.md) · [Первая установка](docs/installation.ru.md) · [Калибровка](docs/calibration.md) · [План](ROADMAP.md) · [Участие](CONTRIBUTING.md)

<p align="center">
  <img src="web/boot.png" width="320" alt="Aleonic DR-1802U"><br>
  <em>Заставка рации · кадр из эмулятора сборки 0.17.2</em>
</p>
<p align="center">
  <a href="https://alex-electron.github.io/Aleonic-1802U/"><img src="assets/launch-ru.svg" alt="Открыть веб-прошивальщик и CPS" width="480"></a>
</p>
<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>

Собственная прошивка и приложение для **Baofeng DR-1802U**. Разрабатываем приёмник, драйверы, средства программирования и восстановления.

**Публичного релиза прошивки пока нет.** Онлайн-запись отключена. [Исходники 0.18.7 и инструкция по сборке](development/README.md#сборка-0187) доступны для разработчиков. Проверить компиляцию можно без рации. Для персонального пакета нужен собственный дамп совместимой Night 1.2 или Aleonic 0.18.5 B31. Установка на заводскую прошивку пока не поддерживается.

## Экраны рации

Кадры из эмулятора Aleonic 0.18.7. Уровни сигнала и активность в спектре смоделированы. Нажмите на экран, чтобы увеличить его.

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screens/radio-home.png"><img src="docs/screens/radio-home.png" width="320" alt="VFO · Приём FM"></a><br>
      <strong>VFO · Приём FM</strong><br>
      Частота, порог шумоподавителя и история сигнала
    </td>
    <td align="center" width="50%">
      <a href="docs/screens/radio-spectrum.png"><img src="docs/screens/radio-spectrum.png" width="320" alt="Спектр и водопад"></a><br>
      <strong>Спектр и водопад</strong><br>
      Полоса 800 кГц с центром на 433,425 МГц
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screens/radio-menu.png"><img src="docs/screens/radio-menu.png" width="320" alt="Главное меню"></a><br>
      <strong>Главное меню</strong><br>
      Выбор зон, сканирования и настройки цифровыми клавишами
    </td>
    <td align="center" width="50%">
      <a href="docs/screens/radio-audio.png"><img src="docs/screens/radio-audio.png" width="320" alt="Звук при приёме FM"></a><br>
      <strong>Звук при приёме FM</strong><br>
      Регулировка уровня и график компрессии
    </td>
  </tr>
</table>

## Что уже работает

| Компонент | Возможности | Ограничения |
| --- | --- | --- |
| [Приложение](https://alex-electron.github.io/Aleonic-1802U/) | Русский и английский интерфейс, локальная обработка файлов | Прямой Web Serial проходит испытания. Каталог одобренных прошивок пуст |
| Редактор каналов CPS | Импорт AUCTUSA6 размером 101 996 байт, просмотр FM и DMR, изменение названий и частот RX по кабелю, экспорт CSV | В CSV попадает список каналов. Для восстановления нужен исходный файл |
| Калибровка | Чтение заводских данных из копии Flash размером 4 МиБ, расчёт поправок приёма, сохранение профиля размером 16 байт | Профиль пока сохраняется только на компьютере |
| [P25 Phase 1](firmware/p25/stream.c) | Синхронизация C4FM, строгая проверка идентификатора сети при 48 кГц | В открытой части пока нет декодера речи, Phase 2, транкинга и передачи |
| [Код рации](firmware/calibration/receiver.c) | Чтение калибровки, проверка профиля и расчёт частоты и показаний RSSI | Предстоит связать с собственным радиодрайвером |

## Начало работы без установленных программ

1. Откройте [инструкцию для новой рации](docs/installation.ru.md). Для веб-приложения не нужны Python, отдельная CPS или промежуточная прошивка.
2. Откройте [Aleonic онлайн](https://alex-electron.github.io/Aleonic-1802U/) или локальный **web/index.html** в настольном Chrome или Edge. Подключите кабель PL2303 к выключенной рации. Нажмите **Выбрать USB-порт**. Работа с файлами доступна и без кабеля.
3. **Каналы · CPS**. Для включённой 0.18.7 в режиме HOST выберите **Считать включённую Aleonic 0.18.7**. Для сохранённых каналов нажмите **Считать из Flash Aleonic** и следуйте подсказке READY. Для обычной загрузки со штатным протоколом выберите **Считать штатный CPS**. Начальная скорость определяется автоматически. Доступен и ручной ввод.
4. **Калибровка → Считать калибровки**. После READY выключите рацию на три секунды и включите. Сохраните ACAL и выберите этот файл для сверки. Можно также открыть свою копию Flash 4 МиБ. Профиль поправок RX сохраняется отдельно в ARX.
5. Для первой прошивки откройте [инструкцию по установке и восстановлению](docs/installation.ru.md). В ней разделены доступные операции и этапы, которые ещё проходят проверку.

## Разработка

Нужны Python 3.10 или новее, Node.js от 20, Bash и компилятор C11 с UBSan. Кабель не нужен. В Debian установите компилятор и Python командой `sudo apt install build-essential python3`. Установите Node.js отдельно, если системная версия ниже 20. В macOS установите инструменты разработчика через `xcode-select --install`, Python 3 и Node.js через менеджер пакетов.

```sh
bash check.sh
python3 tools/review.py
```

Тесты создают синтетические данные и проверяют CRC, поправки обоих знаков, повреждённые профили, синхронизацию P25, инверсию и шум. Для дополнительного теста интерфейса установите Playwright и его Chromium в отдельной среде разработки. Выполните `node tests/ui.cjs`, когда пакет доступен Node.js.

В Linux с `mipsel-linux-gnu-gcc-12` и binutils выполните `bash firmware/build-modules.sh`. Если инструменты установлены вне /usr, задайте префикс через `MIPS_ROOT`. Скрипт выводит каталог с тестовым ELF, двоичным кодом и таблицей символов. Сборка останавливается при неразрешённых ссылках. Для проверки старта в SRAM установите Python-пакет Unicorn и выполните `python3 tests/boot.py КАТАЛОГ` с выведенным путём. Из Flash доступна только область настроек в режиме чтения. **Не прошивайте диагностический образ.**

## Выпуски

Каждая одобренная версия получает тег Git, выпуск на GitHub, архив исходников, готовый бинарник, SHA-256 и описание на двух языках. [Условия выпуска](docs/release.md) определяют, что проверить до создания тега. Лабораторные образы с параметрами конкретной рации в выпуск не входят. Код проекта доступен под [лицензией MIT](LICENSE). См. [условия для таблиц и шрифтов](development/README.md). Не прикладывайте к публичным отчётам резервные копии, сервисные данные и персональные идентификаторы.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
