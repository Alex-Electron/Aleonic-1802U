# Contributing to Aleonic

Use short topic branches and explain the hardware revision, observed behaviour, expected result and test evidence. Keep code, regression tests and both language guides together. Run `bash check.sh` and `python3 tools/review.py`. Distinguish model, emulator, radio readback and listener results. Never include a device backup, contact list, keys, identifiers or calibration samples in a patch.

Use original implementations. Record the provenance of generated assets and constants. Keep tests synthetic. Any change to the memory map needs a sector allowlist, refusal cases, a recovery test and a full before/after comparison. A change to radio settings must preserve unrelated bytes.

Version numbers have three numeric parts. Increase the first for a major release, the second for a substantial change and the third for smaller iterations. Reset lower components to zero. Boot slot counters are independent. See [release checklist](docs/release.md).

<p align="center">
  <a href="https://ko-fi.com/G2F222TXLI"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Ko-fi"></a>
  <a href="https://www.donationalerts.com/r/alex_electron"><img src="https://img.shields.io/badge/Donate-DonationAlerts-fb5b2d?style=for-the-badge&amp;logo=donationalerts&amp;logoColor=white" alt="DonationAlerts"></a>
</p>
