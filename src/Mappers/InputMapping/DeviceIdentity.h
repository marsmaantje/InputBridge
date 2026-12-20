#pragma once

// -----------------------------------------------------------------------------
// What an SDL joystick GUID says about a device (stage 9). Engine-free.
//
// SDL writes the 16 byte GUID as 32 hex characters, bytes in order. For USB and
// Bluetooth HID devices the layout is: bus (2 bytes, little endian), CRC of the
// name (2), vendor id (2), zero (2), product id (2), zero (2), version (2),
// driver signature (1), driver data (1). A GUID with no vendor and product
// (virtual joysticks, some old devices) carries a name instead.
//
// InputBridge sometimes appends a suffix (Wii Remote bridge joysticks add a
// hash of the HID path). Only the first 32 characters are the device kind.
// -----------------------------------------------------------------------------

#include <cstdint>
#include <cstdio>
#include <string>

namespace InputMapping {

struct DeviceIdentity {
    bool valid = false;
    std::string base;          // the first 32 hex characters, lower case
    std::string suffix;        // anything after them (machine specific)
    uint16_t bus = 0;
    uint16_t vendor = 0;
    uint16_t product = 0;
    uint16_t version = 0;
    bool hasModel() const { return vendor != 0 || product != 0; }
};

inline int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

inline DeviceIdentity ParseDeviceGuid(const std::string& guid) {
    DeviceIdentity id;
    if (guid.size() < 32) return id;
    uint8_t bytes[16];
    for (int i = 0; i < 16; ++i) {
        const int hi = HexValue(guid[2 * i]), lo = HexValue(guid[2 * i + 1]);
        if (hi < 0 || lo < 0) return id;
        bytes[i] = static_cast<uint8_t>(hi * 16 + lo);
    }
    id.valid = true;
    id.base = guid.substr(0, 32);
    for (char& c : id.base)
        if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    id.suffix = guid.substr(32);
    id.bus = static_cast<uint16_t>(bytes[0] | bytes[1] << 8);
    // A GUID that carries vendor and product has zero bytes at 6-7 and 10-11.
    const bool hid = bytes[6] == 0 && bytes[7] == 0 && bytes[10] == 0 && bytes[11] == 0;
    if (hid) {
        id.vendor = static_cast<uint16_t>(bytes[4] | bytes[5] << 8);
        id.product = static_cast<uint16_t>(bytes[8] | bytes[9] << 8);
        id.version = static_cast<uint16_t>(bytes[12] | bytes[13] << 8);
    }
    return id;
}

// A coarse family used for the loosest match. Empty when the model is unknown.
inline std::string FamilyFromIds(uint16_t vendor, uint16_t product) {
    switch (vendor) {
    case 0x054c: // Sony
        switch (product) {
        case 0x0268: return "ps3";
        case 0x05c4: case 0x09cc: case 0x0ba0: return "ps4";
        case 0x0ce6: case 0x0df2: return "ps5";
        default: return "";
        }
    case 0x045e: return "xbox"; // Microsoft
    case 0x057e: return "switch"; // Nintendo
    default: return "";
    }
}

inline std::string FamilyLabel(const std::string& family) {
    if (family == "ps3") return "PS3 controller";
    if (family == "ps4") return "PS4 controller";
    if (family == "ps5") return "PS5 controller";
    if (family == "xbox") return "Xbox controller";
    if (family == "switch") return "Nintendo Switch controller";
    return "";
}

// A name for a device the profile refers to. `deviceName` is the connected
// device's name when known.
inline std::string DeviceLabel(const DeviceIdentity& id, const std::string& deviceName = "") {
    if (!deviceName.empty()) return deviceName;
    if (!id.valid) return "Unknown device";
    if (const std::string family = FamilyLabel(FamilyFromIds(id.vendor, id.product)); !family.empty()) return family;
    if (id.hasModel()) {
        char buf[48];
        std::snprintf(buf, sizeof buf, "Device %04x:%04x", id.vendor, id.product);
        return buf;
    }
    return "Device " + id.base.substr(0, 8);
}

} // namespace InputMapping
