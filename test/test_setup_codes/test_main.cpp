// Host unit tests for matter_logic setup-code helpers — pio test -e native
//
// These guard the values MatterDeviceProvider derives from the MATTER_DEVICE_*
// build flags: which passcodes/discriminators are legal, the SPAKE2+ salt,
// the build date reported to controllers, and the manual pairing code.

#include <unity.h>
#include <cstring>
#include <string>

#include "SetupCodes.h"

using namespace matter_logic;

void setUp() {}
void tearDown() {}

// ── Passcode / discriminator validation ─────────────────────────────────────
static void test_valid_passcodes() {
    TEST_ASSERT_TRUE(isValidSetupPasscode(1));
    TEST_ASSERT_TRUE(isValidSetupPasscode(20202021));   // SDK test passcode
    TEST_ASSERT_TRUE(isValidSetupPasscode(26250002));   // plant sensor
    TEST_ASSERT_TRUE(isValidSetupPasscode(99999998));
}

static void test_out_of_range_passcodes_are_rejected() {
    TEST_ASSERT_FALSE(isValidSetupPasscode(0));
    TEST_ASSERT_FALSE(isValidSetupPasscode(99999999));
    TEST_ASSERT_FALSE(isValidSetupPasscode(100000000));
}

static void test_trivial_passcodes_are_rejected() {
    const uint32_t trivial[] = {11111111, 22222222, 33333333, 44444444, 55555555,
                                66666666, 77777777, 88888888, 12345678, 87654321};
    for (uint32_t p : trivial) {
        TEST_ASSERT_FALSE_MESSAGE(isValidSetupPasscode(p), std::to_string(p).c_str());
    }
}

static void test_discriminator_range() {
    TEST_ASSERT_TRUE(isValidDiscriminator(0));
    TEST_ASSERT_TRUE(isValidDiscriminator(3840));
    TEST_ASSERT_TRUE(isValidDiscriminator(4095));
    TEST_ASSERT_FALSE(isValidDiscriminator(4096));
}

static void test_spake2p_iteration_range() {
    TEST_ASSERT_FALSE(isValidSpake2pIterationCount(999));
    TEST_ASSERT_TRUE(isValidSpake2pIterationCount(1000));
    TEST_ASSERT_TRUE(isValidSpake2pIterationCount(100000));
    TEST_ASSERT_FALSE(isValidSpake2pIterationCount(100001));
}

// ── Salt ────────────────────────────────────────────────────────────────────
static void test_salt_uses_serial_then_filler() {
    uint8_t salt[16];
    deriveSalt("PS-1", salt, sizeof(salt));
    TEST_ASSERT_EQUAL_UINT8('P', salt[0]);
    TEST_ASSERT_EQUAL_UINT8('S', salt[1]);
    TEST_ASSERT_EQUAL_UINT8('-', salt[2]);
    TEST_ASSERT_EQUAL_UINT8('1', salt[3]);
    TEST_ASSERT_EQUAL_UINT8(4 + 0x53, salt[4]);
    TEST_ASSERT_EQUAL_UINT8(15 + 0x53, salt[15]);
}

static void test_salt_truncates_long_serial() {
    uint8_t salt[16];
    deriveSalt("ABCDEFGHIJKLMNOPQRSTUVWXYZ", salt, sizeof(salt));
    TEST_ASSERT_EQUAL_MEMORY("ABCDEFGHIJKLMNOP", salt, 16);
}

static void test_salt_differs_per_serial() {
    uint8_t a[16], b[16];
    deriveSalt("PS-2625-001", a, sizeof(a));
    deriveSalt("PS-2625-002", b, sizeof(b));
    TEST_ASSERT_TRUE(std::memcmp(a, b, sizeof(a)) != 0);
}

static void test_salt_handles_null_serial() {
    uint8_t salt[16];
    deriveSalt(nullptr, salt, sizeof(salt));
    TEST_ASSERT_EQUAL_UINT8(0x53, salt[0]);
}

// ── Build date ──────────────────────────────────────────────────────────────
static void test_parse_build_date_single_digit_day() {
    Date d = parseBuildDate("Feb  3 2026");
    TEST_ASSERT_EQUAL_UINT16(2026, d.year);
    TEST_ASSERT_EQUAL_UINT8(2, d.month);
    TEST_ASSERT_EQUAL_UINT8(3, d.day);
}

static void test_parse_build_date_two_digit_day() {
    Date d = parseBuildDate("Nov 27 2026");
    TEST_ASSERT_EQUAL_UINT16(2026, d.year);
    TEST_ASSERT_EQUAL_UINT8(11, d.month);
    TEST_ASSERT_EQUAL_UINT8(27, d.day);
}

static void test_parse_compiler_date() {
    Date d = parseBuildDate(__DATE__);
    TEST_ASSERT_TRUE(d.month >= 1 && d.month <= 12);
    TEST_ASSERT_TRUE(d.day >= 1 && d.day <= 31);
    TEST_ASSERT_TRUE(d.year >= 2024);
}

static void test_parse_bad_date() {
    TEST_ASSERT_EQUAL_UINT8(0, parseBuildDate("garbage").month);
    TEST_ASSERT_EQUAL_UINT8(0, parseBuildDate(nullptr).month);
}

// ── Manual pairing code ─────────────────────────────────────────────────────
static void test_manual_code_matches_sdk_test_vector() {
    // Passcode 20202021 + discriminator 3840 is the CHIP SDK's documented
    // default; its manual code is 34970112332.
    TEST_ASSERT_EQUAL_STRING("34970112332", manualPairingCode(20202021, 3840).c_str());
}

static void test_manual_code_is_11_digits() {
    std::string code = manualPairingCode(26250002, 1002);
    TEST_ASSERT_EQUAL_size_t(11, code.size());
    for (char c : code) TEST_ASSERT_TRUE(c >= '0' && c <= '9');
}

static void test_manual_code_changes_with_passcode() {
    TEST_ASSERT_TRUE(manualPairingCode(26250001, 1001) != manualPairingCode(26250002, 1001));
}

static void test_manual_code_rejects_invalid_input() {
    TEST_ASSERT_TRUE(manualPairingCode(12345678, 3840).empty());
    TEST_ASSERT_TRUE(manualPairingCode(20202021, 5000).empty());
}

static void test_verhoeff_detects_single_digit_error() {
    std::string code = manualPairingCode(20202021, 3840);
    std::string body = code.substr(0, 10);
    std::string typo = body;
    typo[3] = (typo[3] == '9') ? '0' : static_cast<char>(typo[3] + 1);
    TEST_ASSERT_TRUE(verhoeffCheckDigit(typo) != code[10]);
}

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_valid_passcodes);
    RUN_TEST(test_out_of_range_passcodes_are_rejected);
    RUN_TEST(test_trivial_passcodes_are_rejected);
    RUN_TEST(test_discriminator_range);
    RUN_TEST(test_spake2p_iteration_range);
    RUN_TEST(test_salt_uses_serial_then_filler);
    RUN_TEST(test_salt_truncates_long_serial);
    RUN_TEST(test_salt_differs_per_serial);
    RUN_TEST(test_salt_handles_null_serial);
    RUN_TEST(test_parse_build_date_single_digit_day);
    RUN_TEST(test_parse_build_date_two_digit_day);
    RUN_TEST(test_parse_compiler_date);
    RUN_TEST(test_parse_bad_date);
    RUN_TEST(test_manual_code_matches_sdk_test_vector);
    RUN_TEST(test_manual_code_is_11_digits);
    RUN_TEST(test_manual_code_changes_with_passcode);
    RUN_TEST(test_manual_code_rejects_invalid_input);
    RUN_TEST(test_verhoeff_detects_single_digit_error);
    return UNITY_END();
}
