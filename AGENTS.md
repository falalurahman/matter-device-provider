# AGENTS.md — MatterDeviceProvider

Guide for people and coding agents (Claude Code, Codex, Cursor...) using or
changing this library.

**Contents:** [What it does](#what-it-does) · [Add it to a project](#add-it-to-a-project) ·
[Build flags](#build-flags) · [API](#api) · [How it works](#how-it-works) ·
[Verify on a device](#verify-on-a-device) · [Upgrading](#upgrading-a-project-to-a-new-version) ·
[Developing the library](#developing-the-library) · [Releasing](#releasing-a-new-version) ·
[Troubleshooting](#troubleshooting) · [Rules for agents](#rules-for-agents)

---

## What it does

Out of the box, an esp_matter device uses the SDK's *example* providers:
vendor `TEST_VENDOR`, product `TEST_PRODUCT`, setup passcode `20202021` and
discriminator `3840`. Every device built that way looks the same to a
controller, and the codes printed by your firmware (if it prints build-flag
values) don't match what the device actually accepts.

This library replaces the example providers with two that read
`MATTER_DEVICE_*` build flags:

| Provider | Supplies |
|---|---|
| `DeviceInstanceInfoProvider` | Vendor/product name and ID, product label, part number, URL, serial number, hardware version, manufacturing date, rotating device ID |
| `CommissionableDataProvider` | Setup passcode, discriminator, SPAKE2+ salt, iteration count and verifier |

Device attestation still uses the SDK's test certificate, so controllers show
an "uncertified accessory" warning, which is expected for DIY devices.

## Repository layout

```
src/MatterDeviceProvider.h    public API + build-flag defaults
src/MatterDeviceProvider.cpp  provider classes, install(), pairing-code helpers
src/SetupCodes.h              pure C++17: validation, salt, build date, manual code
test/test_setup_codes/        Unity tests for SetupCodes.h (run on the host)
examples/basic/main.cpp       minimal usage with esp_matter
library.json                  PlatformIO manifest (version lives here)
platformio.ini                native test env only; not used by consumers
CHANGELOG.md                  release notes
```

---

## Add it to a project

1. **`platformio.ini`**: add the library, pinned to a tag. Never use a branch,
   or builds change under you:

   ```ini
   lib_deps =
       https://github.com/falalurahman/matter-device-provider.git#v1.0.0
   ```

   If the project already has a `lib/MatterDeviceProvider/` copy, delete it.
   Otherwise PlatformIO finds two libraries with the same name.

2. **`platformio.ini`**: set the device's flags (see [Build flags](#build-flags)),
   usually in the shared section every environment extends:

   ```ini
   build_flags =
       -D MATTER_DEVICE_PRODUCT_NAME=\"Matter\ Plant\ Sensor\"
       -D MATTER_DEVICE_PRODUCT_LABEL=\"Plant\ Sensor\"
       -D MATTER_DEVICE_SERIAL_NUMBER=\"PS-2625-002\"
       -D MATTER_DEVICE_SETUP_PASSCODE=26250002
       -D MATTER_DEVICE_SETUP_DISCRIMINATOR=1002
   ```

3. **`sdkconfig.defaults`**: switch esp_matter to custom providers:

   ```
   CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER=y
   CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER=y
   ```

   Then delete the generated `sdkconfig.<env>` files (and `.pio/build/<env>`
   if the build misbehaves) so the new defaults are applied.

4. **Code**: call `install()` before `esp_matter::start()`:

   ```cpp
   #include <MatterDeviceProvider.h>

   bool MatterInit::start() {
       // ... OpenThread platform config, if any ...
       MatterDeviceProvider::install();
       esp_err_t err = esp_matter::start(eventCB);
       // ...
   }
   ```

5. **Print the pairing info** while the device is not commissioned:

   ```cpp
   if (!isCommissioned()) MatterDeviceProvider::printPairingInfo();
   ```

6. **Build every target** of the project, flash one board, and check the
   serial output (see [Verify on a device](#verify-on-a-device)).

---

## Build flags

All are optional. Strings need escaped quotes and spaces in `platformio.ini`:
`-D MATTER_DEVICE_PRODUCT_NAME=\"My\ Light\"`.

| Flag | Default | Notes |
|---|---|---|
| `MATTER_DEVICE_SETUP_PASSCODE` | `20202021` | 1..99999998. Not `00000000`, `11111111`, ..., `88888888`, `12345678`, `87654321`. Checked at compile time. |
| `MATTER_DEVICE_SETUP_DISCRIMINATOR` | `3840` | 0..4095. Give every device on your network a different one. Checked at compile time. |
| `MATTER_DEVICE_SPAKE2P_ITERATION_COUNT` | `1000` | 1000..100000. Higher is slower to compute at first pairing. |
| `MATTER_DEVICE_SERIAL_NUMBER` | `"MD-0000-001"` | Also seeds the SPAKE2+ salt and the rotating device ID, so make it unique per physical device. |
| `MATTER_DEVICE_VENDOR_NAME` | `"DIY Matter"` | Shown in controller apps. |
| `MATTER_DEVICE_VENDOR_ID` | `0xFFF1` | Keep `0xFFF1` with the SDK test attestation certificate. |
| `MATTER_DEVICE_PRODUCT_NAME` | `"Matter Device"` | Shown in controller apps. |
| `MATTER_DEVICE_PRODUCT_ID` | `0x8000` | Keep `0x8000`..`0x801F` with the test certificate. |
| `MATTER_DEVICE_PRODUCT_LABEL` | product name | |
| `MATTER_DEVICE_PART_NUMBER` | `""` | |
| `MATTER_DEVICE_PRODUCT_URL` | `""` | |
| `MATTER_DEVICE_HW_VERSION` | `1` | |
| `MATTER_DEVICE_HW_VERSION_STRING` | `"v1.0"` | |

The manufacturing date reported to controllers is the firmware's build date.

---

## API

Everything is in `namespace MatterDeviceProvider` (`#include <MatterDeviceProvider.h>`).

| Function | When | Description |
|---|---|---|
| `bool install()` | before `esp_matter::start()` | Registers both providers. Returns `false` (and logs an error) if the sdkconfig options are missing. |
| `uint32_t setupPasscode()` | any time | Passcode from the build flags. |
| `uint16_t setupDiscriminator()` | any time | Discriminator from the build flags. |
| `String getManualPairingCode()` | after `start()` | 11-digit code generated by the stack. |
| `String getQRCodePayload()` | after `start()` | `MT:...` payload generated by the stack. |
| `String getQRCodeUrl()` | after `start()` | Web page that renders the QR code. |
| `bool pairingCodeMatchesBuildFlags()` | after `start()` | `true` if the stack's manual code equals the one computed from the build flags. |
| `void printPairingInfo()` | after `start()` | Prints identity, setup values and pairing codes to `Serial`, with a warning if the check above fails. |

`SetupCodes.h` (`namespace matter_logic`) is also public and has no SDK
dependencies: `isValidSetupPasscode()`, `isValidDiscriminator()`,
`isValidSpake2pIterationCount()`, `deriveSalt()`, `parseBuildDate()`,
`manualPairingCode()`, `verhoeffCheckDigit()`. Projects can use it in their own
host tests.

---

## How it works

- **Registration.** esp_matter calls `setup_providers()` inside
  `esp_matter::start()`, after the CHIP stack is initialised and before the
  server opens the commissioning window. With the `CONFIG_CUSTOM_*` options it
  installs whatever was passed to `set_custom_commissionable_data_provider()` /
  `set_custom_device_instance_info_provider()`, which is what `install()` does.
  Calling `SetCommissionableDataProvider()` yourself after `start()` is too
  late: by then the window is open, advertising discriminator `3840` and
  accepting only passcode `20202021`.
- **SPAKE2+ verifier.** Computed on first request (when the commissioning
  window opens) on the Matter task, where crypto and CHIP memory are ready.
  It is cached afterwards. Already-commissioned devices never compute it.
- **Salt.** 16 bytes: the serial number's bytes, padded with `i + 0x53`
  (`matter_logic::deriveSalt`). Deterministic, so a given serial number and
  passcode always produce the same verifier.
- **Rotating device ID.** First 16 bytes of SHA-256(serial number).
- **Changing codes on a commissioned device** doesn't affect existing pairings:
  fabrics keep their own keys. New codes apply the next time the device is
  commissioned (after a factory reset).

---

## Verify on a device

Flash, open the serial monitor and wait for the pairing block:

```
──────── Matter pairing ────────
Vendor              : DIY Matter (0xFFF1)
Product             : Matter Plant Sensor (0x8000)
Serial number       : PS-2625-002
Setup passcode      : 26250002
Discriminator       : 1002
Manual pairing code : 05198616027
QR code payload     : MT:...
QR code (open URL)  : https://project-chip.github.io/connectedhomeip/qrcode.html?data=MT%3A...
────────────────────────────────
```

- No `WARNING:` line means the stack generated the same manual code as the
  build flags, so the providers are in effect.
- Pair with the manual code or the QR code. The controller app should show the
  product name from the build flags.

To compute a manual code without a device (for labels or docs), use
`matter_logic::manualPairingCode(passcode, discriminator)` on the host.

---

## Upgrading a project to a new version

1. Read `CHANGELOG.md` for the new tag, especially for major-version bumps.
2. Change the tag in the project's `lib_deps`
   (`...matter-device-provider.git#v1.1.0`).
3. Rebuild every target, flash one board, and check the pairing block.
4. Commit the `platformio.ini` change on its own, with the version in the message.

PlatformIO caches the library in `.pio/libdeps/<env>/`. If a tag change
doesn't seem to apply, delete that folder.

---

## Developing the library

Run the host tests:

```bash
pio test -e native
```

To try changes in a real firmware project before releasing, point the project
at your local clone instead of the tag, temporarily:

```ini
lib_deps =
    symlink://../matter-device-provider
```

Build and flash the project, then switch `lib_deps` back to a tag before
committing the project. Never commit a project that uses `symlink://`.

Guidelines:
- Keep `MatterDeviceProvider.h` free of SDK headers other than `sdkconfig.h`,
  so including it stays cheap and doesn't leak CHIP types into application code.
- Put any logic that can run without the SDK in `SetupCodes.h`, with tests in
  `test/test_setup_codes/`.
- Wrap SDK code in `#ifdef CONFIG_ESP_MATTER_ENABLE_DATA_MODEL`, as the
  existing files do.

---

## Releasing a new version

1. Update `"version"` in `library.json` and add a `CHANGELOG.md` entry.
   Bump the major version for anything that changes the API, a build flag's
   meaning, the sdkconfig requirements, or the derived salt (which would change
   the verifier for existing serial numbers).
2. `pio test -e native` must pass.
3. Build at least one consumer project with `symlink://` for each chip family
   it targets (ESP32, ESP32-C6, ESP32-H2).
4. Commit, tag and push:

   ```bash
   git commit -am "Release v1.1.0"
   git tag -a v1.1.0 -m "v1.1.0"
   git push origin main v1.1.0
   ```

5. Update consumer projects as described in [Upgrading](#upgrading-a-project-to-a-new-version).

Never move or delete a published tag: projects pinned to it would silently
build different code.

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| `WARNING: the stack is not using the build-flag setup codes` | `CONFIG_CUSTOM_*_PROVIDER` missing (delete `sdkconfig.<env>` after adding it), or `install()` ran after `esp_matter::start()`. |
| `install()` logs "enable CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER..." | Same: the sdkconfig options aren't active in the generated config. |
| `static assertion failed: MATTER_DEVICE_SETUP_PASSCODE must be ...` | The passcode, discriminator or iteration count flag is invalid. |
| `Multiple libraries named MatterDeviceProvider` / duplicate symbols | The project still has a `lib/MatterDeviceProvider/` copy. Delete it. |
| Controller finds the device but pairing fails | A stale `sdkconfig.<env>` still selects the example provider. Delete it and rebuild. |
| Two devices interfere while pairing | They share a discriminator. Give each a different `MATTER_DEVICE_SETUP_DISCRIMINATOR`. |
| `Could not find the package with 'https://github.com/...'` | No network or no access to the repository. Private repos need git credentials (or a token in CI). |

---

## Rules for agents

- Run `pio test -e native` before committing library changes, and build at
  least one consumer project via `symlink://` when changing
  `MatterDeviceProvider.cpp`.
- Don't change the salt derivation, the build-flag names or their defaults
  without a major version bump and a CHANGELOG entry.
- Never retag or delete a released tag.
- In consumer projects, pin `lib_deps` to a tag, never a branch or `symlink://`.
- Run consumer firmware builds one at a time. A Matter build uses most of the
  machine's CPU and RAM, so never start several in parallel.
