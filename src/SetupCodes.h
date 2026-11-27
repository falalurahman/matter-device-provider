// SetupCodes.h — Matter onboarding values: validation, derivation, pairing code.
//
// Pure C++17 (no SDK includes) so the rules are unit-tested on the host.
// MatterDeviceProvider uses these to turn the MATTER_DEVICE_* build flags into
// what the device actually advertises.
//
// References: Matter Core Specification, section 5.1 "Onboarding Payload"
// (5.1.1.6 setup passcode, 5.1.4.1 manual pairing code, Verhoeff check digit).

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace matter_logic {

// ── Validation ──────────────────────────────────────────────────────────────
constexpr uint32_t kMaxSetupPasscode     = 99999998;
constexpr uint16_t kMaxSetupDiscriminator = 0x0FFF;   // 12 bits
constexpr uint32_t kMinSpake2pIterations = 1000;
constexpr uint32_t kMaxSpake2pIterations = 100000;

// Valid passcodes are 1..99999998, excluding the spec's trivial values.
constexpr bool isValidSetupPasscode(uint32_t passcode) {
    return passcode >= 1 && passcode <= kMaxSetupPasscode &&
           passcode != 11111111 && passcode != 22222222 && passcode != 33333333 &&
           passcode != 44444444 && passcode != 55555555 && passcode != 66666666 &&
           passcode != 77777777 && passcode != 88888888 &&
           passcode != 12345678 && passcode != 87654321;
}

constexpr bool isValidDiscriminator(uint32_t discriminator) {
    return discriminator <= kMaxSetupDiscriminator;
}

constexpr bool isValidSpake2pIterationCount(uint32_t count) {
    return count >= kMinSpake2pIterations && count <= kMaxSpake2pIterations;
}

// ── SPAKE2+ salt ────────────────────────────────────────────────────────────
// Deterministic salt derived from the serial number: serial bytes first, then
// filler bytes (i + 0x53). Same scheme as the smart-fan project, so devices
// built from the same serial get the same verifier. The spec requires 16–32
// bytes; callers pass a 16-byte buffer.
inline void deriveSalt(const char *serial, uint8_t *salt, size_t saltLen) {
    const size_t serialLen = serial ? std::strlen(serial) : 0;
    for (size_t i = 0; i < saltLen; i++) {
        salt[i] = (i < serialLen) ? static_cast<uint8_t>(serial[i])
                                  : static_cast<uint8_t>(i + 0x53);
    }
}

// ── Build date (Basic Information ManufacturingDate) ────────────────────────
struct Date {
    uint16_t year  = 0;
    uint8_t  month = 0;   // 1..12, 0 if unparseable
    uint8_t  day   = 0;
};

// Parses the compiler's __DATE__ format: "Mmm dd yyyy", e.g. "Feb  3 2026".
inline Date parseBuildDate(const char *date) {
    Date out;
    if (date == nullptr || std::strlen(date) < 11) return out;
    static const char kMonths[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    for (uint8_t i = 0; i < 12; i++) {
        if (std::strncmp(date, kMonths + i * 3, 3) == 0) { out.month = i + 1; break; }
    }
    auto digit = [](char c) -> int { return (c >= '0' && c <= '9') ? c - '0' : 0; };
    out.day  = static_cast<uint8_t>((date[4] == ' ' ? 0 : digit(date[4]) * 10) + digit(date[5]));
    out.year = static_cast<uint16_t>(digit(date[7]) * 1000 + digit(date[8]) * 100 +
                                     digit(date[9]) * 10 + digit(date[10]));
    return out;
}

// ── Manual pairing code (11-digit form, no VID/PID) ─────────────────────────
// Verhoeff check digit over a string of decimal digits.
inline char verhoeffCheckDigit(const std::string &digits) {
    static const uint8_t d[10][10] = {
        {0,1,2,3,4,5,6,7,8,9}, {1,2,3,4,0,6,7,8,9,5}, {2,3,4,0,1,7,8,9,5,6},
        {3,4,0,1,2,8,9,5,6,7}, {4,0,1,2,3,9,5,6,7,8}, {5,9,8,7,6,0,4,3,2,1},
        {6,5,9,8,7,1,0,4,3,2}, {7,6,5,9,8,2,1,0,4,3}, {8,7,6,5,9,3,2,1,0,4},
        {9,8,7,6,5,4,3,2,1,0}};
    static const uint8_t p[8][10] = {
        {0,1,2,3,4,5,6,7,8,9}, {1,5,7,6,2,8,3,0,9,4}, {5,8,0,3,7,9,6,1,4,2},
        {8,9,1,6,0,4,3,5,2,7}, {9,4,5,3,1,2,6,8,7,0}, {4,2,8,6,5,7,3,9,0,1},
        {2,7,9,3,8,0,6,4,1,5}, {7,0,4,6,9,1,3,2,5,8}};
    static const uint8_t inv[10] = {0,4,3,2,1,5,6,7,8,9};
    uint8_t c = 0;
    const size_t n = digits.size();
    for (size_t i = 0; i < n; i++) {
        const uint8_t digit = static_cast<uint8_t>(digits[n - 1 - i] - '0');
        c = d[c][p[(i + 1) % 8][digit]];
    }
    return static_cast<char>('0' + inv[c]);
}

// Manual pairing code a Matter app accepts for this passcode/discriminator.
// Only the top 4 bits of the discriminator are encoded (the "short" form).
// Returns an empty string for invalid inputs.
inline std::string manualPairingCode(uint32_t passcode, uint16_t discriminator) {
    if (!isValidSetupPasscode(passcode) || !isValidDiscriminator(discriminator)) return {};
    const uint32_t shortDisc = (discriminator >> 8) & 0x0F;
    const uint32_t chunk1 = (shortDisc >> 2) & 0x03;                       // 1 digit (VID/PID flag = 0)
    const uint32_t chunk2 = ((shortDisc & 0x03) << 14) | (passcode & 0x3FFF);  // 5 digits
    const uint32_t chunk3 = passcode >> 14;                                // 4 digits

    char buf[12];
    std::snprintf(buf, sizeof(buf), "%01u%05u%04u", static_cast<unsigned>(chunk1),
                  static_cast<unsigned>(chunk2), static_cast<unsigned>(chunk3));
    std::string code(buf);
    code.push_back(verhoeffCheckDigit(code));
    return code;
}

}  // namespace matter_logic
