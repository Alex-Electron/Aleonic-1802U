# Aleonic

[Русский](README.ru.md) · [First installation](docs/installation.md) · [Calibration](docs/calibration.md) · [Roadmap](ROADMAP.md) · [Contributing](CONTRIBUTING.md)

Independent firmware and a local radio workbench for the **Baofeng DR-1802U**. The project is developing the receiver, hardware support, programming tools and recovery path together.

**Development status — no public firmware release yet.** The current build produces modules for an emulator. Flashing them as firmware could leave the radio unable to boot. The public release will require an independent boot path and radio processor, preservation of each radio’s factory data, and documented hardware tests.

## What you can do today

| Component | Available | Boundary |
| --- | --- | --- |
| [Workbench](web/index.html) | English and Russian, local file processing | Live cable operations are confined to the separate lab setup |
| Channel editor (CPS) | Open a 101,996-byte AUCTUSA6 backup, view FM and DMR channels, edit labels and export CSV | CSV is a list for review. It does not contain a complete codeplug |
| Calibration | Read factory values from your own 4 MiB backup, preview RX corrections and save a 16-byte profile | The public workbench does not write the radio |
| [P25 Phase 1](firmware/p25/stream.c) | C4FM sync and strict network identifier validation at 48 kHz | No public voice decoder, Phase 2, trunking or transmission |
| [Device code](firmware/calibration/receiver.c) | Read-only tuning data parser, profile validation and frequency / RSSI calculation | Pending integration with a standalone RF driver |

## Start with an empty computer

1. Download the project source when it becomes available, unzip it and keep the directory structure intact. For an existing checkout, use the directory containing this README.
2. Open **web/index.html** directly in a modern desktop browser. File mode needs no driver, account, compiler or network connection. If you have Python 3, running `python3 console.py` from the project directory also opens a local server. Close it with Ctrl+C.
3. For **CPS**, choose **Open backup**. Use an original export with its 772-byte header. The table shows receive frequencies in MHz. Changing a name affects the exported CSV only. Keep the original file.
4. For **Calibration**, choose **Open flash backup**. Select a raw backup from this particular radio. Change the frequency offset in Hz and the displayed signal level in dB. **Save RX profile** downloads an ARX file. **Reset offsets** restores the factory baseline in the editor.
5. For a first installation, follow the [installation and recovery guide](docs/installation.md). It separates instructions available today from steps still under qualification.

## Development

Use Python 3.10+, Node.js 20+, Bash and a C11 compiler with UBSan. No cable is needed. On Debian with the standard package repositories, install the compiler and Python with `sudo apt install build-essential python3`. Install Node.js 20 or later separately if the system version is older. On macOS, install the Command Line Tools with `xcode-select --install` and use Python 3 and Node.js from your package manager.

```sh
bash check.sh
python3 tools/review.py
```

The tests generate synthetic radio data. They exercise CRC checks, positive and negative receiver adjustments, damaged profiles, P25 timing, inverted signals and noise. For the optional browser test, install Playwright in a disposable development environment, install its Chromium browser and run `node tests/ui.cjs` with that package available to Node.

On a Linux host with `mipsel-linux-gnu-gcc-12` and matching binutils, run `bash firmware/build-modules.sh`. Set `MIPS_ROOT` to the toolchain prefix if it differs from /usr. The printed directory contains a test ELF, raw module bytes and symbols. The link fails on undefined functions. **There is no reset entry or installer in those modules.**

## Release contract

Each approved version gets a matching Git tag, GitHub Release, source archive, installable binary, SHA-256 manifest and bilingual release notes. The [release checklist](docs/release.md) defines the evidence needed before tagging. Existing device-specific research builds are excluded. [MIT license](LICENSE) applies to the source tracked here. Keep service data, personal identifiers and radio backups out of public issues.
