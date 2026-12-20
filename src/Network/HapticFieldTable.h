#pragma once

#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

/**
 * @file HapticFieldTable.h
 *
 * The single source of truth for every OSC-receivable haptic command:
 * path, liblo type string, argument names, effect kind, side and a one line
 * description. Engine-free (no liblo, no ImGui, no SDL) so the unit tests, the
 * Output pane "Command reference", the OSC registration in OSCServer and the
 * generated Markdown reference all read the same data.
 *
 * Adding an effect means adding one row here; nothing else lists paths.
 */

/// Which HapticDispatcher::Dispatch* call a field maps to.
enum class HapticEffectKind {
    Rumble, Constant, PeriodicNew, PeriodicLegacy, Condition, Gain,
    XboxTrigger,
    DsFeedback, DsWeapon, DsVibration, DsSlopeFeedback,
    DsMultiPositionFeedback, DsMultiPositionVibration,
    DsBow, DsGalloping, DsMachine, DsOff
};

namespace HapticFieldTable {

struct Entry {
    const char*      fieldId;     ///< FieldDescriptor::id in the input catalog.
    const char*      path;        ///< Default OSC path (the user can change it in the Protocols editor).
    const char*      typespec;    ///< liblo type string, one letter per argument.
    const char*      argNames;    ///< Comma separated, exactly strlen(typespec) names.
    HapticEffectKind kind;
    const char*      side;        ///< "left" / "right" for DualSense triggers, else nullptr.
    const char*      wsEffect;    ///< "effect" value of the WebSocket JSON message.
    const char*      wsEffectType;///< "effect_type" for wsEffect == "dualsense_trigger", else nullptr.
    const char*      description;
    bool             legacy;      ///< Older argument layout kept for compatibility.
};

inline constexpr Entry kEntries[] = {
    { "haptic_rumble",    "/haptic/rumble",    "iiffi",
      "id,slot,low_freq,high_freq,duration_ms", HapticEffectKind::Rumble, nullptr,
      "rumble", nullptr, "Rumble with a low and a high frequency motor.", false },
    { "haptic_constant",  "/haptic/constant",  "iifi",
      "id,slot,strength,duration_ms", HapticEffectKind::Constant, nullptr,
      "constant", nullptr, "Constant force effect.", false },
    { "haptic_periodic",  "/haptic/periodic",  "iiififfii",
      "id,slot,wave_type,strength,period,magnitude,offset,phase,duration_ms", HapticEffectKind::PeriodicNew, nullptr,
      "periodic", nullptr, "Periodic force. wave_type: 0 Sine, 1 Square, 2 Triangle, 3 SawtoothUp, 4 SawtoothDown.", false },
    { "haptic_periodic",  "/haptic/periodic",  "iififfii",
      "id,slot,strength,period,magnitude,offset,phase,duration_ms", HapticEffectKind::PeriodicLegacy, nullptr,
      "periodic", nullptr, "Periodic force without wave_type (always Sine).", true },
    { "haptic_condition", "/haptic/condition", "iiiffffffi",
      "id,slot,ctype,right_sat,left_sat,right_coeff,left_coeff,deadband,center,duration_ms", HapticEffectKind::Condition, nullptr,
      "condition", nullptr, "Condition effect. ctype: 0 Spring, 1 Damper, 2 Inertia, 3 Friction.", false },
    { "haptic_gain",      "/haptic/gain",      "ii",
      "id,gain", HapticEffectKind::Gain, nullptr,
      "gain", nullptr, "Global gain of the device, 0..100. No slot, no subchannel form.", false },
    { "xbox_trigger",     "/haptic/xbox/trigger", "iiii",
      "id,left_intensity,right_intensity,duration_ms", HapticEffectKind::XboxTrigger, nullptr,
      "xbox_trigger", nullptr, "Xbox impulse trigger.", false },

    { "ds_trigger_left_feedback",   "/haptic/dualsense/trigger/left/feedback",   "iii",
      "id,position,strength", HapticEffectKind::DsFeedback, "left",
      "dualsense_trigger", "feedback", "Adaptive trigger: feedback.", false },
    { "ds_trigger_right_feedback",  "/haptic/dualsense/trigger/right/feedback",  "iii",
      "id,position,strength", HapticEffectKind::DsFeedback, "right",
      "dualsense_trigger", "feedback", "Adaptive trigger: feedback.", false },
    { "ds_trigger_left_weapon",     "/haptic/dualsense/trigger/left/weapon",     "iiii",
      "id,start_position,end_position,strength", HapticEffectKind::DsWeapon, "left",
      "dualsense_trigger", "weapon", "Adaptive trigger: weapon.", false },
    { "ds_trigger_right_weapon",    "/haptic/dualsense/trigger/right/weapon",    "iiii",
      "id,start_position,end_position,strength", HapticEffectKind::DsWeapon, "right",
      "dualsense_trigger", "weapon", "Adaptive trigger: weapon.", false },
    { "ds_trigger_left_vibration",  "/haptic/dualsense/trigger/left/vibration",  "iiii",
      "id,position,amplitude,frequency", HapticEffectKind::DsVibration, "left",
      "dualsense_trigger", "vibration", "Adaptive trigger: vibration.", false },
    { "ds_trigger_right_vibration", "/haptic/dualsense/trigger/right/vibration", "iiii",
      "id,position,amplitude,frequency", HapticEffectKind::DsVibration, "right",
      "dualsense_trigger", "vibration", "Adaptive trigger: vibration.", false },
    { "ds_trigger_left_slope_feedback",  "/haptic/dualsense/trigger/left/slope_feedback",  "iiiii",
      "id,start_position,end_position,start_strength,end_strength", HapticEffectKind::DsSlopeFeedback, "left",
      "dualsense_trigger", "slope_feedback", "Adaptive trigger: slope feedback.", false },
    { "ds_trigger_right_slope_feedback", "/haptic/dualsense/trigger/right/slope_feedback", "iiiii",
      "id,start_position,end_position,start_strength,end_strength", HapticEffectKind::DsSlopeFeedback, "right",
      "dualsense_trigger", "slope_feedback", "Adaptive trigger: slope feedback.", false },
    { "ds_trigger_left_multi_position_feedback",  "/haptic/dualsense/trigger/left/multi_position_feedback",  "iiiiiiiiiii",
      "id,strength_0,strength_1,strength_2,strength_3,strength_4,strength_5,strength_6,strength_7,strength_8,strength_9",
      HapticEffectKind::DsMultiPositionFeedback, "left",
      "dualsense_trigger", "multi_position_feedback", "Adaptive trigger: multi position feedback (ten strengths).", false },
    { "ds_trigger_right_multi_position_feedback", "/haptic/dualsense/trigger/right/multi_position_feedback", "iiiiiiiiiii",
      "id,strength_0,strength_1,strength_2,strength_3,strength_4,strength_5,strength_6,strength_7,strength_8,strength_9",
      HapticEffectKind::DsMultiPositionFeedback, "right",
      "dualsense_trigger", "multi_position_feedback", "Adaptive trigger: multi position feedback (ten strengths).", false },
    { "ds_trigger_left_multi_position_vibration",  "/haptic/dualsense/trigger/left/multi_position_vibration",  "iiiiiiiiiiii",
      "id,frequency,amplitude_0,amplitude_1,amplitude_2,amplitude_3,amplitude_4,amplitude_5,amplitude_6,amplitude_7,amplitude_8,amplitude_9",
      HapticEffectKind::DsMultiPositionVibration, "left",
      "dualsense_trigger", "multi_position_vibration", "Adaptive trigger: multi position vibration (one frequency, ten amplitudes).", false },
    { "ds_trigger_right_multi_position_vibration", "/haptic/dualsense/trigger/right/multi_position_vibration", "iiiiiiiiiiii",
      "id,frequency,amplitude_0,amplitude_1,amplitude_2,amplitude_3,amplitude_4,amplitude_5,amplitude_6,amplitude_7,amplitude_8,amplitude_9",
      HapticEffectKind::DsMultiPositionVibration, "right",
      "dualsense_trigger", "multi_position_vibration", "Adaptive trigger: multi position vibration (one frequency, ten amplitudes).", false },
    { "ds_trigger_left_bow",        "/haptic/dualsense/trigger/left/bow",        "iiiii",
      "id,start_position,end_position,strength,snap_force", HapticEffectKind::DsBow, "left",
      "dualsense_trigger", "bow", "Adaptive trigger: bow.", false },
    { "ds_trigger_right_bow",       "/haptic/dualsense/trigger/right/bow",       "iiiii",
      "id,start_position,end_position,strength,snap_force", HapticEffectKind::DsBow, "right",
      "dualsense_trigger", "bow", "Adaptive trigger: bow.", false },
    { "ds_trigger_left_galloping",  "/haptic/dualsense/trigger/left/galloping",  "iiiiii",
      "id,start_position,end_position,first_foot,second_foot,frequency", HapticEffectKind::DsGalloping, "left",
      "dualsense_trigger", "galloping", "Adaptive trigger: galloping.", false },
    { "ds_trigger_right_galloping", "/haptic/dualsense/trigger/right/galloping", "iiiiii",
      "id,start_position,end_position,first_foot,second_foot,frequency", HapticEffectKind::DsGalloping, "right",
      "dualsense_trigger", "galloping", "Adaptive trigger: galloping.", false },
    { "ds_trigger_left_machine",    "/haptic/dualsense/trigger/left/machine",    "iiiiiii",
      "id,start_position,end_position,amplitude_a,amplitude_b,frequency,period", HapticEffectKind::DsMachine, "left",
      "dualsense_trigger", "machine", "Adaptive trigger: machine.", false },
    { "ds_trigger_right_machine",   "/haptic/dualsense/trigger/right/machine",   "iiiiiii",
      "id,start_position,end_position,amplitude_a,amplitude_b,frequency,period", HapticEffectKind::DsMachine, "right",
      "dualsense_trigger", "machine", "Adaptive trigger: machine.", false },
    { "ds_trigger_left_off",        "/haptic/dualsense/trigger/left/off",        "i",
      "id", HapticEffectKind::DsOff, "left",
      "dualsense_trigger", "off", "Adaptive trigger: off. Takes the device id only.", false },
    { "ds_trigger_right_off",       "/haptic/dualsense/trigger/right/off",       "i",
      "id", HapticEffectKind::DsOff, "right",
      "dualsense_trigger", "off", "Adaptive trigger: off. Takes the device id only.", false },
};

inline constexpr std::size_t kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

/// A caveat about how one kind of device plays the commands above. Shown under
/// the table in the Output pane and in the generated Markdown.
struct DeviceNote {
    const char* device;
    const char* text;
};

inline constexpr DeviceNote kDeviceNotes[] = {
    { "Wii Remote",
      "Wii rumble is faked by rapidly turning it on and off, so Bluetooth timing issues make it inconsistent." },
};

/// Subchannel effects (`/haptic/<effect>/<slot>`): same arguments as the fixed path.
/// Gain has no slot and therefore no subchannel form.
inline bool HasSubchannelForm(HapticEffectKind kind) {
    switch (kind) {
    case HapticEffectKind::Rumble:
    case HapticEffectKind::Constant:
    case HapticEffectKind::PeriodicNew:
    case HapticEffectKind::PeriodicLegacy:
    case HapticEffectKind::Condition:
        return true;
    default:
        return false;
    }
}

/// Number of arguments in the type string.
inline std::size_t ArgCount(const Entry& e) { return std::strlen(e.typespec); }

/// Number of comma separated names in argNames (0 for an empty string).
inline std::size_t ArgNameCount(const Entry& e) {
    if (!e.argNames || !*e.argNames) return 0;
    std::size_t n = 1;
    for (const char* p = e.argNames; *p; ++p) if (*p == ',') ++n;
    return n;
}

/// "iiffi (id, slot, low_freq, ...)" style one line signature.
inline std::string Signature(const Entry& e) {
    std::string out = e.typespec;
    out += " (";
    for (const char* p = e.argNames; *p; ++p) {
        out += *p;
        if (*p == ',') out += ' ';
    }
    out += ')';
    return out;
}

/// Example message in `oscsend` syntax with plausible values, e.g.
/// `oscsend localhost 9068 /haptic/rumble iiffi 0 0 0.5 0.5 200`.
/// Values are 0 for ints and 0.5 for floats; id and slot are 0; the last
/// argument named duration_ms is 200.
inline std::string ExampleCommand(const Entry& e, int port, const std::string& pathOverride = {}) {
    std::string out = "oscsend localhost " + std::to_string(port) + " ";
    out += pathOverride.empty() ? e.path : pathOverride;
    out += ' ';
    out += e.typespec;

    std::string_view names = e.argNames;
    std::size_t pos = 0;
    for (const char* t = e.typespec; *t; ++t) {
        const std::size_t comma = names.find(',', pos);
        const std::string_view name = names.substr(pos, comma == std::string_view::npos ? comma : comma - pos);
        pos = comma == std::string_view::npos ? names.size() : comma + 1;

        out += ' ';
        if (name == "duration_ms") out += "200";
        else if (*t == 'f')        out += "0.5";
        else                       out += "0";
    }
    return out;
}

/// Markdown reference generated from the table. The committed copy lives in
/// docs/Haptic_Reference.md; a test compares the two.
inline std::string GenerateMarkdown() {
    std::string md;
    md += "# InputBridge haptic command reference\n\n";
    md += "<!-- Generated from src/Network/HapticFieldTable.h. Do not edit by hand. -->\n\n";
    md += "All paths are the built-in defaults. A path can be changed per field in the Protocols editor.\n";
    md += "The first argument is always the virtual device id. The `slot` argument is required wherever it is listed, "
          "also on subchannel paths, and is the one that is used.\n\n";
    md += "| OSC path | Type string | Arguments | WebSocket `effect` | Notes |\n";
    md += "| --- | --- | --- | --- | --- |\n";
    for (const Entry& e : kEntries) {
        md += "| `"; md += e.path; md += "` | `"; md += e.typespec; md += "` | ";
        for (const char* p = e.argNames; *p; ++p) {
            if (p == e.argNames) md += '`';
            if (*p == ',') md += "`, `"; else md += *p;
        }
        md += "` | `"; md += e.wsEffect; md += '`';
        if (e.wsEffectType) { md += " + `effect_type` `"; md += e.wsEffectType; md += '`'; }
        md += " | "; md += e.description;
        if (e.legacy) md += " (legacy layout)";
        md += " |\n";
    }
    md += "\n## Subchannel paths\n\n";
    md += "`/haptic/<effect>/<slot>` with effect `rumble`, `constant`, `periodic` or `condition` and a non-negative integer slot. "
          "The arguments are identical to the fixed path. Use it for hosts that deliver only one message per path per frame "
          "(for example Resonite). `/haptic/gain` has no subchannel form.\n";
    md += "\n## Device notes\n\n";
    for (const DeviceNote& n : kDeviceNotes) {
        md += "- **"; md += n.device; md += ":** "; md += n.text; md += '\n';
    }
    return md;
}

} // namespace HapticFieldTable
