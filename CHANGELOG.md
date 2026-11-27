# Changelog

All notable changes to this library. Versions follow [Semantic Versioning](https://semver.org/):
a breaking change to the API, build flags or sdkconfig requirements bumps the major version.

## 1.0.0 — 2026-11-27

First release as a standalone library, extracted from the smart-fan project and
reworked:

- Device instance info and commissionable data providers configured with
  `MATTER_DEVICE_*` build flags.
- Providers are installed with esp_matter's custom-provider hooks before
  `esp_matter::start()`, so the commissioning window opens with the
  build-flag codes. (The smart-fan version installed them after start, which
  left the device advertising the SDK test codes.)
- SPAKE2+ verifier computed on first use, on the Matter task.
- Compile-time validation of passcode, discriminator and iteration count.
- Rotating device ID unique ID derived from the serial number.
- Pairing code helpers (`getManualPairingCode`, `getQRCodePayload`,
  `getQRCodeUrl`, `printPairingInfo`) and a self-check against the build flags.
- Host unit tests for `SetupCodes.h` (`pio test -e native`).
