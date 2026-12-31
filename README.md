# Aleonic

[Русский](README.ru.md) · [First installation](docs/installation.md) · [Calibration](docs/calibration.md) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

<p align="center">
  <img src="web/boot.png" width="320" alt="Aleonic DR-1802U"><br>
  <em>Radio boot screen · emulator capture from build 0.17.2</em>
</p>
<p align="center">
  <a href="https://alex-electron.github.io/Aleonic-1802U/"><img src="assets/launch-en.svg" alt="Open web flasher and CPS" width="480"></a>
</p>
<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>

Independent firmware and a local radio workbench for the **Baofeng DR-1802U**. The project is developing the receiver, hardware support, programming tools and recovery path together.

**No public firmware release yet.** Online writes are disabled. [Build the 0.18.7 development firmware](development/README.md) from source. Anyone can test compilation without hardware. A personal installer requires your own compatible Night 1.2 or Aleonic 0.18.5 B31 dump. Installation from stock firmware is unsupported.

## On the radio

Aleonic 0.18.7 running in the emulator. Signal levels and spectrum activity are simulated. Select a screen to enlarge it.

<table>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screens/radio-home.png"><img src="docs/screens/radio-home.png" width="320" alt="VFO · FM reception"></a><br>
      <strong>VFO · FM reception</strong><br>
      Frequency, squelch and signal history
    </td>
    <td align="center" width="50%">
      <a href="docs/screens/radio-spectrum.png"><img src="docs/screens/radio-spectrum.png" width="320" alt="Spectrum and waterfall"></a><br>
      <strong>Spectrum and waterfall</strong><br>
      An 800 kHz span centred on 433.425 MHz
    </td>
  </tr>
  <tr>
    <td align="center" width="50%">
      <a href="docs/screens/radio-menu.png"><img src="docs/screens/radio-menu.png" width="320" alt="Main menu"></a><br>
      <strong>Main menu</strong><br>
      Number keys open zones, scan and tuning
    </td>
    <td align="center" width="50%">
      <a href="docs/screens/radio-audio.png"><img src="docs/screens/radio-audio.png" width="320" alt="FM receive audio"></a><br>
      <strong>FM receive audio</strong><br>
      Level control and the compression curve
    </td>
  </tr>
</table>

## What you can do today

| Component | Available | Boundary |
| --- | --- | --- |
| [Workbench](https://alex-electron.github.io/Aleonic-1802U/) | English and Russian, local file processing | Direct Web Serial is experimental. The approved firmware catalog is empty |
| Channel editor (CPS) | Open a 101,996-byte AUCTUSA6 backup, view FM and DMR channels, edit names and RX over a cable, export CSV | CSV is a list for review. It does not contain a complete codeplug |
| Calibration | Read factory values from your own 4 MiB backup, preview RX corrections and save a 16-byte profile | Profiles are local files only |
| [P25 Phase 1](firmware/p25/stream.c) | C4FM sync and strict network identifier validation at 48 kHz | No public voice decoder, Phase 2, trunking or transmission |
| [Device code](firmware/calibration/receiver.c) | Read-only tuning data parser, profile validation and frequency / RSSI calculation | Pending integration with a standalone RF driver |

## Start with an empty computer

1. Read the [new radio guide](docs/installation.md). No Python, separate CPS package or intermediate firmware is required for the web app.
2. Open [Aleonic online](https://alex-electron.github.io/Aleonic-1802U/) or the local **web/index.html** in desktop Chrome or Edge. Attach a PL2303 programming cable with the radio off and select **Choose USB port**. Files can also be opened without a cable.
3. **Channel editor · CPS**. For 0.18.7 in HOST mode choose **Read running Aleonic 0.18.7**. For stored settings choose **Read Aleonic flash** and follow READY. For standard firmware start normally and choose **Read standard CPS**. Automatic baud detection and manual selection are available.
4. **Calibration → Read calibration**. At READY turn the radio off for three seconds and back on. Save ACAL and select that file to verify it. You can also open a 4 MiB backup. RX adjustments use a separate ARX profile.
5. For a first installation, follow the [installation and recovery guide](docs/installation.md). It separates instructions available today from steps still under qualification.

## Development

Use Python 3.10+, Node.js 20+, Bash and a C11 compiler with UBSan. No cable is needed. On Debian with the standard package repositories, install the compiler and Python with `sudo apt install build-essential python3`. Install Node.js 20 or later separately if the system version is older. On macOS, install the Command Line Tools with `xcode-select --install` and use Python 3 and Node.js from your package manager.

```sh
bash check.sh
python3 tools/review.py
```

The tests generate synthetic radio data. They exercise CRC checks, positive and negative receiver adjustments, damaged profiles, P25 timing, inverted signals and noise. For the optional browser test, install Playwright in a disposable development environment, install its Chromium browser and run `node tests/ui.cjs` with that package available to Node.

On a Linux host with `mipsel-linux-gnu-gcc-12` and matching binutils, run `bash firmware/build-modules.sh`. Set `MIPS_ROOT` to the toolchain prefix if it differs from /usr. The printed directory contains a test ELF, raw module bytes and symbols. The link fails on undefined functions. The separate SRAM probe runs under Unicorn with only the settings area mapped read-only. Run `python3 tests/boot.py DIR` with the printed directory. **Do not flash the probe.**

## Release contract

Each approved version gets a matching Git tag, GitHub Release, source archive, installable binary, SHA-256 manifest and bilingual release notes. The [release checklist](docs/release.md) defines the evidence needed before tagging. Existing device-specific research builds are excluded. Project code uses the [MIT license](LICENSE). See [third-party notices](development/README.md). Keep service data, personal identifiers and radio backups out of public issues.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
