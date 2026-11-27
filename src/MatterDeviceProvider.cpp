// MatterDeviceProvider.cpp — device identity and setup codes from build flags
//
// Based on the smart-fan project's MatterDeviceProvider, with two changes:
//   - providers are registered through esp_matter's custom-provider hooks, which
//     install them inside esp_matter::start() before the commissioning window
//     opens (installing them after start() leaves the device advertising the
//     SDK test codes);
//   - the SPAKE2+ verifier is computed on first use, on the Matter task, once
//     the stack's crypto and memory are initialised.

#include <sdkconfig.h>
#ifdef CONFIG_ESP_MATTER_ENABLE_DATA_MODEL

#include "MatterDeviceProvider.h"
#include "SetupCodes.h"

#include <Arduino.h>
#include <cstring>
#include <esp_matter_providers.h>
#include <app/server/OnboardingCodesUtil.h>
#include <crypto/CHIPCryptoPAL.h>
#include <lib/core/CHIPError.h>
#include <lib/support/Span.h>
#include <platform/CommissionableDataProvider.h>
#include <platform/DeviceInstanceInfoProvider.h>

// Reject bad build flags at compile time instead of failing to commission.
static_assert(matter_logic::isValidSetupPasscode(MATTER_DEVICE_SETUP_PASSCODE),
              "MATTER_DEVICE_SETUP_PASSCODE must be 1..99999998 and not a trivial value "
              "(11111111, 22222222, ..., 12345678, 87654321)");
static_assert(matter_logic::isValidDiscriminator(MATTER_DEVICE_SETUP_DISCRIMINATOR),
              "MATTER_DEVICE_SETUP_DISCRIMINATOR must be 0..4095");
static_assert(matter_logic::isValidSpake2pIterationCount(MATTER_DEVICE_SPAKE2P_ITERATION_COUNT),
              "MATTER_DEVICE_SPAKE2P_ITERATION_COUNT must be 1000..100000");

using chip::ByteSpan;
using chip::MutableByteSpan;

namespace {

CHIP_ERROR copyString(const char *src, char *buf, size_t bufSize) {
    const size_t len = strlen(src);
    if (len >= bufSize) return CHIP_ERROR_BUFFER_TOO_SMALL;
    memcpy(buf, src, len + 1);
    return CHIP_NO_ERROR;
}

// ── Device instance info ────────────────────────────────────────────────────
class DeviceInstanceInfo : public chip::DeviceLayer::DeviceInstanceInfoProvider {
public:
    CHIP_ERROR GetVendorName(char *buf, size_t size) override { return copyString(MATTER_DEVICE_VENDOR_NAME, buf, size); }
    CHIP_ERROR GetVendorId(uint16_t &id) override { id = MATTER_DEVICE_VENDOR_ID; return CHIP_NO_ERROR; }
    CHIP_ERROR GetProductName(char *buf, size_t size) override { return copyString(MATTER_DEVICE_PRODUCT_NAME, buf, size); }
    CHIP_ERROR GetProductId(uint16_t &id) override { id = MATTER_DEVICE_PRODUCT_ID; return CHIP_NO_ERROR; }
    CHIP_ERROR GetPartNumber(char *buf, size_t size) override { return copyString(MATTER_DEVICE_PART_NUMBER, buf, size); }
    CHIP_ERROR GetProductURL(char *buf, size_t size) override { return copyString(MATTER_DEVICE_PRODUCT_URL, buf, size); }
    CHIP_ERROR GetProductLabel(char *buf, size_t size) override { return copyString(MATTER_DEVICE_PRODUCT_LABEL, buf, size); }
    CHIP_ERROR GetSerialNumber(char *buf, size_t size) override { return copyString(MATTER_DEVICE_SERIAL_NUMBER, buf, size); }
    CHIP_ERROR GetHardwareVersion(uint16_t &v) override { v = MATTER_DEVICE_HW_VERSION; return CHIP_NO_ERROR; }
    CHIP_ERROR GetHardwareVersionString(char *buf, size_t size) override { return copyString(MATTER_DEVICE_HW_VERSION_STRING, buf, size); }

    // The firmware build date stands in for a manufacturing date.
    CHIP_ERROR GetManufacturingDate(uint16_t &year, uint8_t &month, uint8_t &day) override {
        const matter_logic::Date d = matter_logic::parseBuildDate(__DATE__);
        if (d.month == 0) return CHIP_ERROR_NOT_IMPLEMENTED;
        year = d.year; month = d.month; day = d.day;
        return CHIP_NO_ERROR;
    }

    // Unique per device: first 16 bytes of SHA-256(serial number).
    CHIP_ERROR GetRotatingDeviceIdUniqueId(MutableByteSpan &span) override {
        constexpr size_t kLen = 16;   // CHIP_DEVICE_CONFIG_ROTATING_DEVICE_ID_UNIQUE_ID_LENGTH
        if (span.size() < kLen) return CHIP_ERROR_BUFFER_TOO_SMALL;
        uint8_t digest[chip::Crypto::kSHA256_Hash_Length];
        const char *serial = MATTER_DEVICE_SERIAL_NUMBER;
        ReturnErrorOnFailure(chip::Crypto::Hash_SHA256(
            reinterpret_cast<const uint8_t *>(serial), strlen(serial), digest));
        memcpy(span.data(), digest, kLen);
        span.reduce_size(kLen);
        return CHIP_NO_ERROR;
    }
};

// ── Commissionable data (setup passcode, discriminator, SPAKE2+) ────────────
class CommissionableData : public chip::DeviceLayer::CommissionableDataProvider {
public:
    CommissionableData() {
        matter_logic::deriveSalt(MATTER_DEVICE_SERIAL_NUMBER, mSalt, sizeof(mSalt));
    }

    CHIP_ERROR GetSetupDiscriminator(uint16_t &d) override { d = MATTER_DEVICE_SETUP_DISCRIMINATOR; return CHIP_NO_ERROR; }
    CHIP_ERROR SetSetupDiscriminator(uint16_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
    CHIP_ERROR GetSetupPasscode(uint32_t &p) override { p = MATTER_DEVICE_SETUP_PASSCODE; return CHIP_NO_ERROR; }
    CHIP_ERROR SetSetupPasscode(uint32_t) override { return CHIP_ERROR_NOT_IMPLEMENTED; }
    CHIP_ERROR GetSpake2pIterationCount(uint32_t &n) override { n = MATTER_DEVICE_SPAKE2P_ITERATION_COUNT; return CHIP_NO_ERROR; }

    CHIP_ERROR GetSpake2pSalt(MutableByteSpan &buf) override {
        return chip::CopySpanToMutableSpan(ByteSpan(mSalt), buf);
    }

    CHIP_ERROR GetSpake2pVerifier(MutableByteSpan &buf, size_t &outLen) override {
        if (!mHaveVerifier) {
            // PBKDF2 + P-256 math: a few hundred ms at 1000 iterations, done once.
            chip::Crypto::Spake2pVerifier verifier;
            ReturnErrorOnFailure(verifier.Generate(MATTER_DEVICE_SPAKE2P_ITERATION_COUNT,
                                                   ByteSpan(mSalt), MATTER_DEVICE_SETUP_PASSCODE));
            MutableByteSpan serialized(mVerifier);
            ReturnErrorOnFailure(verifier.Serialize(serialized));
            mVerifierLen  = serialized.size();
            mHaveVerifier = true;
        }
        outLen = mVerifierLen;
        return chip::CopySpanToMutableSpan(ByteSpan(mVerifier, mVerifierLen), buf);
    }

private:
    uint8_t mSalt[chip::Crypto::kSpake2p_Min_PBKDF_Salt_Length];
    chip::Crypto::Spake2pVerifierSerialized mVerifier;
    size_t mVerifierLen  = 0;
    bool   mHaveVerifier = false;
};

DeviceInstanceInfo sDeviceInstanceInfo;
CommissionableData sCommissionableData;

}  // namespace

namespace MatterDeviceProvider {

bool install() {
#if CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER && CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER
    esp_matter::set_custom_commissionable_data_provider(&sCommissionableData);
    esp_matter::set_custom_device_instance_info_provider(&sDeviceInstanceInfo);
    return true;
#else
    log_e("MatterDeviceProvider: enable CONFIG_CUSTOM_COMMISSIONABLE_DATA_PROVIDER and "
          "CONFIG_CUSTOM_DEVICE_INSTANCE_INFO_PROVIDER in sdkconfig.defaults; "
          "the device will use the SDK test setup codes");
    return false;
#endif
}

uint32_t setupPasscode()      { return MATTER_DEVICE_SETUP_PASSCODE; }
uint16_t setupDiscriminator() { return MATTER_DEVICE_SETUP_DISCRIMINATOR; }

// ── Pairing codes ───────────────────────────────────────────────────────────
// BLE + on-network discovery, matching what the commissioning window advertises.
static chip::RendezvousInformationFlags rendezvousFlags() {
    return chip::RendezvousInformationFlags(chip::RendezvousInformationFlag::kBLE,
                                            chip::RendezvousInformationFlag::kOnNetwork);
}

// Large enough for the 11/21-digit manual code and the "MT:..." QR payload.
static constexpr size_t kCodeBufLen = 128;

String getManualPairingCode() {
    char buf[kCodeBufLen] = {};
    chip::MutableCharSpan span(buf);
    if (GetManualPairingCode(span, rendezvousFlags()) != CHIP_NO_ERROR) return String();
    return String(span.data(), span.size());
}

String getQRCodePayload() {
    char buf[kCodeBufLen] = {};
    chip::MutableCharSpan span(buf);
    if (GetQRCode(span, rendezvousFlags()) != CHIP_NO_ERROR) return String();
    return String(span.data(), span.size());
}

String getQRCodeUrl() {
    const String payload = getQRCodePayload();
    if (payload.isEmpty()) return String();
    char url[256] = {};
    if (GetQRCodeUrl(url, sizeof(url), chip::CharSpan(payload.c_str(), payload.length())) != CHIP_NO_ERROR) {
        return String();
    }
    return String(url);
}

bool pairingCodeMatchesBuildFlags() {
    const std::string expected = matter_logic::manualPairingCode(
        MATTER_DEVICE_SETUP_PASSCODE, MATTER_DEVICE_SETUP_DISCRIMINATOR);
    return expected == getManualPairingCode().c_str();
}

void printPairingInfo() {
    Serial.println("──────── Matter pairing ────────");
    Serial.printf("Vendor              : %s (0x%04X)\n", MATTER_DEVICE_VENDOR_NAME, MATTER_DEVICE_VENDOR_ID);
    Serial.printf("Product             : %s (0x%04X)\n", MATTER_DEVICE_PRODUCT_NAME, MATTER_DEVICE_PRODUCT_ID);
    Serial.printf("Serial number       : %s\n", MATTER_DEVICE_SERIAL_NUMBER);
    Serial.printf("Setup passcode      : %08lu\n", (unsigned long)MATTER_DEVICE_SETUP_PASSCODE);
    Serial.printf("Discriminator       : %u\n", (unsigned)MATTER_DEVICE_SETUP_DISCRIMINATOR);
    Serial.printf("Manual pairing code : %s\n", getManualPairingCode().c_str());
    Serial.printf("QR code payload     : %s\n", getQRCodePayload().c_str());
    Serial.printf("QR code (open URL)  : %s\n", getQRCodeUrl().c_str());
    Serial.println("────────────────────────────────");
    if (!pairingCodeMatchesBuildFlags()) {
        Serial.printf("WARNING: the stack is not using the build-flag setup codes (expected %s). "
                      "Check CONFIG_CUSTOM_*_PROVIDER in sdkconfig.defaults and that "
                      "MatterDeviceProvider::install() runs before esp_matter::start().\n",
                      matter_logic::manualPairingCode(MATTER_DEVICE_SETUP_PASSCODE,
                                                      MATTER_DEVICE_SETUP_DISCRIMINATOR).c_str());
    }
}

}  // namespace MatterDeviceProvider

#endif // CONFIG_ESP_MATTER_ENABLE_DATA_MODEL
