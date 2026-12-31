# First installation and recovery

[Русский](installation.ru.md) · [Home](../README.md)

**Stop before writing. There is no approved image or public cable installer yet.** A radio running an unknown firmware must remain unchanged. The procedure below is the installation contract for the first release. Each pending operation must pass on real hardware before the release is posted.

## Before connecting anything

1. Check the label for **DR-1802U**. Similar names and cases do not establish compatibility. Record the board revision and current firmware version when available.
2. Have a charged battery, stable power, space for several backups and the correct programming cable. The lab cable uses a PL2303 USB serial interface (067B:2303). A matching USB identifier alone does not identify a radio.
3. Start in file mode by opening web/index.html. It works without installing tools. To inspect an existing backup use Calibration. The CPS tab needs a separate codeplug file.
4. When a release is available, use the package for the exact revision and follow its driver instructions. In the extracted directory compare the manifest with `shasum -a 256 -c SHA256SUMS` on macOS, `sha256sum -c SHA256SUMS` on Linux, or `Get-FileHash .\Aleonic.bin -Algorithm SHA256` in Windows PowerShell. A mismatch stops the installation.

## On-device steps pending qualification

- Close any software using the port. Connect one cable. The installer must identify the radio and its memory layout before allowing an operation.
- Read the entire 4,194,304-byte Flash twice before the first write. Verify sector checksums, compare the two reads and keep a second copy off the computer. Also export the settings. A CPS export cannot restore calibration.
- Require a successful read of the tuning file and image rejection table. Verify that the proposed changes exclude factory data and settings. Reject unknown layouts and demonstrate the recovery path before writing.
- Rehearse the plan, explicitly approve the exact version, keep the radio powered, and wait for full readback. Compare every sector to the expected result, including all preserved regions.
- After verification, power off and cold boot. Check version, display, keys, settings, FM, DMR and P25 reception, audio, and a second cold boot. Compare the original calibration with another read.

## If something goes wrong

Before any write, cancel on unknown hardware, inconsistent reads or a missing backup. If a write has started and the outcome is uncertain, keep power connected, preserve the journal and stop. Never retry blindly, format storage or copy another unit's Flash. Use only a recovery procedure verified for that release. A recovery sequence for the independent image has yet to be demonstrated.
