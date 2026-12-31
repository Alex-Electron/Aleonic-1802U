# First use of Aleonic on a Baofeng DR-1802U

[Русский](installation.ru.md) · [Home](../README.md)

**Development preview.** Browser tests use a simulated port. Cable operation and a first installation from factory firmware still need hardware validation. The catalog is empty and installation is locked. Use local files until qualification. The following procedure is for bench testing and the future approved release.

**[Open web flasher and CPS](https://alex-electron.github.io/Aleonic-1802U/)**

Online writes are disabled. Screenshots use Chromium with a simulated port and synthetic data. Do not copy the example values to your radio.

![Open web flasher and CPS](screens/en-start.png)

## 1. Prepare the computer and radio

- Check the **DR-1802U** label and note the firmware version if available. Charge the battery, plug in the computer and prevent sleep.
- Use a side programming cable for this model. The current port filter accepts PL2303 USB ID `067B:2303`. A charging lead cannot program the radio. Connect just one adapter. Keep PTT released.
- Open [the workbench](https://alex-electron.github.io/Aleonic-1802U/) or use the link from an [approved release](https://github.com/Alex-Electron/Aleonic-1802U/releases) in desktop Chrome or Edge. For local use extract **Aleonic-web.zip** completely and open **web/index.html**. This file is also in the source checkout. Choose **English** if needed. No Python, separate programming software, compiler or intermediate firmware is required.
- With power off, fully seat the side plugs and connect USB. Close other serial tools. Click **Choose USB port** and grant access to the newly connected port. This selects the cable. The application checks radio compatibility separately.

If no port appears, unplug and reconnect USB. Check Device Manager → Ports (COM & LPT) on Windows, `ls /dev/cu.*` on macOS or `ls /dev/ttyUSB*` on Linux. Check the connector and obtain the matching PL2303 driver from the cable manufacturer if needed. If port selection is disabled, check browser Web Serial support and use the official HTTPS page on GitHub Pages. Stop if the adapter fails at 921600 baud.

### If Aleonic 0.18.7 is already running

Choose **SCREEN → UART port → HOST** on the radio. Return home and release PTT. In **Channel editor · CPS** select **Read running Aleonic 0.18.7**. Keep the radio on and the channel unchanged. This experimental mode checks the build and reads the current settings twice from RAM. Save ACPS. Calibration still requires a flash read.

For flash reads, READY means the app is waiting for startup. Within 45 seconds switch off for three seconds and turn on again. The activity panel counts incoming bytes. Zero means no incoming data. A nonzero count without a marker means the start sequence was not recognized. You can cancel the wait.

**Optional macOS PL2303 check.** If 921600 fails, enable the pause before reading the running radio. With the port open run `python3 tools/pl2303.py` in the source checkout. This requires Python 3, pyserial, libusb and one PL2303. Only for HOST at 921600 with a mismatched reading, run `python3 tools/pl2303.py --set-host` and type `921600` to confirm. After `921600 8N1 OK` click **Continue reading**. For flash reads perform the check at READY before powering on. The tool changes USB adapter settings for this session. Never use it during writes or standard CPS.

## 2. Save two files for this unit

1. Open **Channel editor · CPS**. For Aleonic click **Read Aleonic flash**, wait for READY, switch off for three seconds and turn on. This shows saved channels in read-only mode and exports a 101,224-byte ACPS file. For a standard radio, start normally and click **Read standard CPS**. Its AUCTUSA6 file is 101,996 bytes. Click **Save original CPS → Verify saved file** and select that download before the next read.
2. Switch off. Under **Firmware**, click **Read flash & check layout**. Wait for **READY**, keep power off for three seconds and turn on. Keep the tab active. The app reads twice, checks each sector and compares the two copies.
3. Click **Save 4 MiB backup**. Record the displayed SHA-256. Choose **Verify saved file** and select that 4,194,304-byte download for a byte comparison. Keep both originals on separate storage. They may contain personal data. Never attach backups to public issues.
4. Check **Calibration** for recognized factory values. Stop if reading fails, backups differ, calibration is unknown or no compatible package is available. Never use another unit's image.

### Separate calibration backup and port speed

After reading flash, choose **Calibration → Save calibration backup → Verify saved file**. To read just the settings region choose **Read calibration** and follow READY. See [ACAL contents](calibration.md).

On timeout expand **Serial speed**. An empty CPS field tries 11 rates from 1200 to 921600. You can enter a custom initial baud rate. Standard CPS transfers data at 115200 after the handshake. Flash reads use HOST, normally 921600. Change this only if the device uses another known rate. The PL2303 driver on Mac may not support 921600. Changing this field cannot reconfigure the radio.

![Checking the saved flash backup](screens/en-backup.png)

## 3. Install only after release approval

Check the release notes for direct installation from your current version. The app automatically matches the radio to a reviewed package. Installation stays disabled without a match. Arbitrary BIN files and module builds cannot be imported.

Click **Install firmware…** and enter the displayed phrase with its version. At **READY** switch off for three seconds and turn on. The app rechecks the backup, rehearses each stage, writes and verifies protected sectors. Keep the cable, power and tab connected until the full 4 MiB readback succeeds and the operation ends. Then power cycle and check the version, display, keys, audio and reception. Read flash again and compare factory values with the original.

![Channel labels and RX and TX frequencies](screens/en-channels.png)

## 4. Configure the receiver

- After normal startup repeat the CPS read, download and file check in step 2. Edit an existing label (1–16 printable ASCII characters) or enter RX in MHz within the same 136–174 or 400–480 MHz band in 10 Hz steps, for example `433.500000`. **TX stays at its previous frequency** even after RX changes. Check the TX column. FM/DMR mode stays unchanged.
- **Save to radio…** rewrites the settings block. Type `SAVE CPS` to confirm. Wait for successful readback, then power cycle and read channels again to check persistence. **Open backup** is for review and export only. Imported files cannot be written to a radio.
- Under **Calibration**, keep offsets at zero without measurements. To preview changes, open your flash backup, adjust the RX frequency and displayed RSSI offsets, then click **Save RX profile**. The ARX file is separate. **Reset offsets** restores the factory baseline in the editor. Applying ARX on the radio is pending.

![Factory values and corrections](screens/en-calibration.png)

## If a write is interrupted

Keep power connected, preserve the tab and save the activity text. Do not retry, clear browser storage or format flash. An unconfirmed write locks further writes in this browser. Report the package version and failed stage to the maintainer. Only follow a recovery procedure verified for that release. Standalone recovery is still pending.

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
