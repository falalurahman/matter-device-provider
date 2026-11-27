// Minimal use of MatterDeviceProvider with the esp_matter SDK directly.
// (Reference only: copy into a PlatformIO ESP-IDF + Arduino project's main/.)
//
// platformio.ini:
//   lib_deps = https://github.com/falalurahman/matter-device-provider.git#v1.0.0
//   build_flags =
//       -D MATTER_DEVICE_PRODUCT_NAME=\"My\ Light\"
//       -D MATTER_DEVICE_SERIAL_NUMBER=\"ML-0001\"
//       -D MATTER_DEVICE_SETUP_PASSCODE=24681357
//       -D MATTER_DEVICE_SETUP_DISCRIMINATOR=2468
//
// sdkconfig.defaults:
//   CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER=y
//   CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER=y

#include <Arduino.h>
#include <esp_matter.h>
#include <MatterDeviceProvider.h>

using namespace esp_matter;

void setup() {
    Serial.begin(115200);

    // 1. Create the node and endpoints.
    static node::config_t nodeConfig;
    node_t *node = node::create(&nodeConfig, nullptr, nullptr);
    static endpoint::on_off_light::config_t lightConfig;
    endpoint::on_off_light::create(node, &lightConfig, ENDPOINT_FLAG_NONE, nullptr);

    // 2. Install the providers BEFORE starting the stack.
    MatterDeviceProvider::install();

    // 3. Start Matter. The commissioning window opens with the build-flag codes.
    esp_matter::start(nullptr);

    // 4. Show how to pair (and warn if the providers are not in effect).
    MatterDeviceProvider::printPairingInfo();
}

void loop() {
    delay(1000);
}
