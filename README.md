# MatterDeviceProvider

Gives an ESP32 Matter device its own identity and setup codes, configured with
build flags, instead of the Matter SDK's test values (`TEST_VENDOR`,
`TEST_PRODUCT`, passcode `20202021`, discriminator `3840`).

- **Device instance info**: vendor and product names, serial number, hardware
  version and manufacturing date in the Basic Information cluster.
- **Commissionable data**: setup passcode, discriminator and the SPAKE2+
  verifier used to pair.
- **Pairing codes**: manual code, QR payload and QR URL from the running stack,
  plus a self-check that they match the build flags.

Works with PlatformIO projects using ESP-IDF + Arduino as a component and the
[esp_matter](https://github.com/espressif/esp-matter) SDK (tested with
esp_matter 1.4.0 and pioarduino platform 55.03.35 on ESP32, ESP32-C6 and
ESP32-H2).

## Quick start

1. **Add the library** to `platformio.ini`, pinned to a release tag:

   ```ini
   lib_deps =
       https://github.com/falalurahman/matter-device-provider.git#v1.0.0
   ```

2. **Configure the device** with build flags:

   ```ini
   build_flags =
       -D MATTER_DEVICE_PRODUCT_NAME=\"My\ Light\"
       -D MATTER_DEVICE_SERIAL_NUMBER=\"ML-0001\"
       -D MATTER_DEVICE_SETUP_PASSCODE=24681357
       -D MATTER_DEVICE_SETUP_DISCRIMINATOR=2468
   ```

3. **Enable the custom providers** in `sdkconfig.defaults`, then delete the
   generated `sdkconfig.<env>` so the change applies:

   ```
   CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER=y
   CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER=y
   ```

4. **Install before starting Matter**, then print the codes:

   ```cpp
   #include <MatterDeviceProvider.h>

   MatterDeviceProvider::install();          // before esp_matter::start()
   esp_matter::start(eventCallback);
   MatterDeviceProvider::printPairingInfo(); // after start()
   ```

See [`examples/basic/main.cpp`](examples/basic/main.cpp) for a complete sketch and
[AGENTS.md](AGENTS.md) for every build flag, the API, upgrading and development.

## Development

```bash
pio test -e native    # host unit tests for src/SetupCodes.h
```
