#pragma once
#include "ProtocolDefinition.h"

#include <string_view>
#include <utility>
#include <vector>

/**
 * BuiltinFieldCatalog
 *
 * The compiled copy of the built-in field catalog. It is the fallback for
 * `protocols/builtin_fields.json`: the shipped file is loaded first, and this
 * table is used only when that file is missing or invalid. A test keeps the
 * two identical.
 *
 * Engine-free (no SDL, no ImGui, no JSON) so the tests and the registry share
 * the same data without starting the application.
 */
namespace BuiltinFieldCatalog {

inline std::vector<FieldDescriptor> BuildOutputFields() {
    std::vector<FieldDescriptor> fields;
    auto add = [&](const char* id, const char* label, const char* cat, FieldType type,
                   const char* oscPath, const char* wsKey) {
        FieldDescriptor fd;
        fd.id             = id;
        fd.label          = label;
        fd.category       = cat;
        fd.type           = type;
        fd.defaultOscPath = oscPath;
        fd.defaultWsKey   = wsKey;
        fd.isBuiltIn      = true;
        fd.isSystem       = false;
        fd.order          = static_cast<int>(fields.size()) + 1;
        fields.push_back(std::move(fd));
    };

    // -- Analog axes ----------------------------------------------------------
    add("axis_steering",   "Steering / Yaw",  "Analog Axes", FieldType::AnalogAxis, "/input/yaw",        "yaw");
    add("axis_throttle",   "Throttle",        "Analog Axes", FieldType::AnalogAxis, "/input/throttle",   "throttle");
    add("axis_clutch",     "Clutch",          "Analog Axes", FieldType::AnalogAxis, "/input/clutch",     "clutch");
    add("axis_brake",      "Brake",           "Analog Axes", FieldType::AnalogAxis, "/input/brake",      "brake");
    add("axis_handbrake",  "Handbrake",       "Analog Axes", FieldType::AnalogAxis, "/input/handbrake",  "handbrake");
    add("axis_pitch",      "Pitch",           "Analog Axes", FieldType::AnalogAxis, "/input/pitch",      "pitch");
    add("axis_roll",       "Roll",            "Analog Axes", FieldType::AnalogAxis, "/input/roll",       "roll");
    add("axis_collective", "Collective",      "Analog Axes", FieldType::AnalogAxis, "/input/collective", "collective");

    // -- Digital: Vehicle -----------------------------------------------------
    add("btn_gear_up",     "Gear Up",         "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_up",   "gear_up");
    add("btn_gear_down",   "Gear Down",       "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_down", "gear_down");
    add("btn_neutral",     "Neutral",         "Digital: Vehicle", FieldType::DigitalButton, "/input/neutral",   "neutral");
    add("btn_reverse",     "Reverse",         "Digital: Vehicle", FieldType::DigitalButton, "/input/reverse",   "reverse");
    add("btn_gear_1",      "1st Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_1",    "gear_1");
    add("btn_gear_2",      "2nd Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_2",    "gear_2");
    add("btn_gear_3",      "3rd Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_3",    "gear_3");
    add("btn_gear_4",      "4th Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_4",    "gear_4");
    add("btn_gear_5",      "5th Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_5",    "gear_5");
    add("btn_gear_6",      "6th Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_6",    "gear_6");
    add("btn_gear_7",      "7th Gear",        "Digital: Vehicle", FieldType::DigitalButton, "/input/gear_7",    "gear_7");
    add("btn_drive_fwd",   "Drive FWD",       "Digital: Vehicle", FieldType::DigitalButton, "/input/fwd",       "fwd");
    add("btn_drive_bwd",   "Drive BWD",       "Digital: Vehicle", FieldType::DigitalButton, "/input/bwd",       "bwd");
    add("btn_drive_awd",   "Drive AWD",       "Digital: Vehicle", FieldType::DigitalButton, "/input/awd",       "awd");
    add("btn_drive_4wd",   "Drive 4WD",       "Digital: Vehicle", FieldType::DigitalButton, "/input/4wd",       "4wd");
    add("btn_difflock_f",  "Diff-lock Front", "Digital: Vehicle", FieldType::DigitalButton, "/input/difflock_front", "difflock_front");
    add("btn_difflock_b",  "Diff-lock Rear",  "Digital: Vehicle", FieldType::DigitalButton, "/input/difflock_rear",  "difflock_rear");

    // -- Digital: Lights ------------------------------------------------------
    add("btn_lights",      "Lights",          "Digital: Lights", FieldType::DigitalButton, "/input/lights",      "lights");
    add("btn_beam",        "Low/High Beam",   "Digital: Lights", FieldType::DigitalButton, "/input/beam",        "beam");
    add("btn_parking",     "Parking Light",   "Digital: Lights", FieldType::DigitalButton, "/input/parking",     "parking");
    add("btn_fog",         "Fog Light",       "Digital: Lights", FieldType::DigitalButton, "/input/fog",         "fog");
    add("btn_turn_left",   "Turn Left",       "Digital: Lights", FieldType::DigitalButton, "/input/turn_left",   "turn_left");
    add("btn_turn_right",  "Turn Right",      "Digital: Lights", FieldType::DigitalButton, "/input/turn_right",  "turn_right");
    add("btn_hazard",      "Hazard",          "Digital: Lights", FieldType::DigitalButton, "/input/hazard",      "hazard");

    // -- Digital: Other -------------------------------------------------------
    add("btn_engine",      "Engine",          "Digital: Other",  FieldType::DigitalButton, "/input/engine",      "engine");
    add("btn_horn",        "Horn",            "Digital: Other",  FieldType::DigitalButton, "/input/horn",        "horn");
    add("btn_cam_switch",  "Camera Switch",   "Digital: Other",  FieldType::DigitalButton, "/input/cam_switch",  "cam_switch");
    add("btn_landing_gear","Landing Gear",    "Digital: Other",  FieldType::DigitalButton, "/input/landing_gear","landing_gear");
    add("btn_boost",       "Boost / Special", "Digital: Other",  FieldType::DigitalButton, "/input/boost",       "boost");
    add("btn_jump",        "Jump",            "Digital: Other",  FieldType::DigitalButton, "/input/jump",        "jump");
    add("btn_weapon_main", "Weapon Main",     "Digital: Other",  FieldType::DigitalButton, "/input/weapon_main", "weapon_main");
    add("btn_weapon_sec",  "Weapon Secondary","Digital: Other",  FieldType::DigitalButton, "/input/weapon_sec",  "weapon_sec");
    add("btn_reload",      "Reload",          "Digital: Other",  FieldType::DigitalButton, "/input/reload",      "reload");

    // -- Sensors: Gyroscope ---------------------------------------------------
    add("sensor_gyro_x",   "Gyro X (pitch)",    "Sensors: Gyroscope",      FieldType::AnalogAxis,   "/sensor/gyro/x",         "gyro_x");
    add("sensor_gyro_y",   "Gyro Y (yaw)",      "Sensors: Gyroscope",      FieldType::AnalogAxis,   "/sensor/gyro/y",         "gyro_y");
    add("sensor_gyro_z",   "Gyro Z (roll)",     "Sensors: Gyroscope",      FieldType::AnalogAxis,   "/sensor/gyro/z",         "gyro_z");

    // -- Sensors: Accelerometer -----------------------------------------------
    add("sensor_accel_x",  "Accel X (lateral)",  "Sensors: Accelerometer", FieldType::AnalogAxis,  "/sensor/accel/x",        "accel_x");
    add("sensor_accel_y",  "Accel Y (vertical)", "Sensors: Accelerometer", FieldType::AnalogAxis,  "/sensor/accel/y",        "accel_y");
    add("sensor_accel_z",  "Accel Z (fore/aft)", "Sensors: Accelerometer", FieldType::AnalogAxis,  "/sensor/accel/z",        "accel_z");

    // -- Sensors: Touchpad ----------------------------------------------------
    add("sensor_touch_x",     "Touch X (centered)",  "Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch/x",        "touch_x");
    add("sensor_touch_y",     "Touch Y (centered)",  "Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch/y",        "touch_y");
    add("sensor_touch_p",     "Touch Pressure",      "Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch/pressure", "touch_pressure");
    add("sensor_touch2_x",    "Touch 2 X (centered)","Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch2/x",       "touch2_x");
    add("sensor_touch2_y",    "Touch 2 Y (centered)","Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch2/y",       "touch2_y");
    add("sensor_touch2_p",    "Touch 2 Pressure",    "Sensors: Touchpad", FieldType::AnalogAxis,    "/sensor/touch2/pressure","touch2_pressure");
    add("sensor_touch_active","Touch Active",        "Sensors: Touchpad", FieldType::DigitalButton, "/sensor/touch/active",   "touch_active");

    // Appended in 6e so that earlier order numbers do not move.
    add("btn_flare", "Flare", "Digital: Other", FieldType::DigitalButton, "/input/flare", "flare");
    add("input_power_up", "Power Up", "Digital: Other", FieldType::DigitalButton, "/input/powerup", "input_powerup");
    add("unflip", "Unflip", "Digital: Vehicle", FieldType::DigitalButton, "/input/unflip", "unflip");
    add("connection_established", "Connection Established", "Digital: Other", FieldType::DigitalButton, "/input/connection_established", "connection_established");

    return fields;
}

inline std::vector<FieldDescriptor> BuildInputFields() {
    std::vector<FieldDescriptor> fields;
    auto add = [&](const char* id, const char* label, const char* cat, const char* oscPath,
                   const char* wsKey, bool isSystem) {
        FieldDescriptor fd;
        fd.id             = id;
        fd.label          = label;
        fd.category       = cat;
        fd.type           = FieldType::AnalogAxis; // haptic input fields are analog
        fd.defaultOscPath = oscPath;
        fd.defaultWsKey   = wsKey;
        fd.isBuiltIn      = true;
        fd.isSystem       = isSystem;
        fd.order          = static_cast<int>(fields.size()) + 1;
        fields.push_back(std::move(fd));
    };

    // -- Haptic feedback fields (received from client) ------------------------
    // Every field named in Network/HapticFieldTable.h is dispatched by its id,
    // so it is a system field: the path and key stay editable, the id and type
    // do not.
    add("haptic_rumble",    "Rumble",               "Haptic", "/haptic/rumble",    "rumble",    true);
    add("haptic_constant",  "Constant Force",       "Haptic", "/haptic/constant",  "constant",  true);
    add("haptic_periodic",  "Periodic Effect",      "Haptic", "/haptic/periodic",  "periodic",  true);
    add("haptic_condition", "Condition Effect",     "Haptic", "/haptic/condition", "condition", true);
    add("haptic_gain",      "Global Gain",          "Haptic", "/haptic/gain",      "gain",      true);
    add("xbox_trigger",     "Xbox Impulse Trigger", "Haptic", "/haptic/xbox/trigger", "xbox_trigger", true);

    add("ds_trigger_left_feedback",   "Left Trigger: Feedback",   "Adaptive Trigger", "/haptic/dualsense/trigger/left/feedback",   "dualsense_trigger_left_feedback",   true);
    add("ds_trigger_right_feedback",  "Right Trigger: Feedback",  "Adaptive Trigger", "/haptic/dualsense/trigger/right/feedback",  "dualsense_trigger_right_feedback",  true);
    add("ds_trigger_left_weapon",     "Left Trigger: Weapon",     "Adaptive Trigger", "/haptic/dualsense/trigger/left/weapon",     "dualsense_trigger_left_weapon",     true);
    add("ds_trigger_right_weapon",    "Right Trigger: Weapon",    "Adaptive Trigger", "/haptic/dualsense/trigger/right/weapon",    "dualsense_trigger_right_weapon",    true);
    add("ds_trigger_left_vibration",  "Left Trigger: Vibration",  "Adaptive Trigger", "/haptic/dualsense/trigger/left/vibration",  "dualsense_trigger_left_vibration",  true);
    add("ds_trigger_right_vibration", "Right Trigger: Vibration", "Adaptive Trigger", "/haptic/dualsense/trigger/right/vibration", "dualsense_trigger_right_vibration", true);
    add("ds_trigger_left_slope_feedback",  "Left Trigger: Slope Feedback",  "Adaptive Trigger", "/haptic/dualsense/trigger/left/slope_feedback",  "dualsense_trigger_left_slope_feedback",  true);
    add("ds_trigger_right_slope_feedback", "Right Trigger: Slope Feedback", "Adaptive Trigger", "/haptic/dualsense/trigger/right/slope_feedback", "dualsense_trigger_right_slope_feedback", true);
    add("ds_trigger_left_multi_position_feedback",  "Left Trigger: Multi-Position Feedback",  "Adaptive Trigger", "/haptic/dualsense/trigger/left/multi_position_feedback",  "dualsense_trigger_left_multi_position_feedback",  true);
    add("ds_trigger_right_multi_position_feedback", "Right Trigger: Multi-Position Feedback", "Adaptive Trigger", "/haptic/dualsense/trigger/right/multi_position_feedback", "dualsense_trigger_right_multi_position_feedback", true);
    add("ds_trigger_left_multi_position_vibration",  "Left Trigger: Multi-Position Vibration",  "Adaptive Trigger", "/haptic/dualsense/trigger/left/multi_position_vibration",  "dualsense_trigger_left_multi_position_vibration",  true);
    add("ds_trigger_right_multi_position_vibration", "Right Trigger: Multi-Position Vibration", "Adaptive Trigger", "/haptic/dualsense/trigger/right/multi_position_vibration", "dualsense_trigger_right_multi_position_vibration", true);
    add("ds_trigger_left_bow",        "Left Trigger: Bow",        "Adaptive Trigger", "/haptic/dualsense/trigger/left/bow",        "dualsense_trigger_left_bow",        true);
    add("ds_trigger_right_bow",       "Right Trigger: Bow",       "Adaptive Trigger", "/haptic/dualsense/trigger/right/bow",       "dualsense_trigger_right_bow",       true);
    add("ds_trigger_left_galloping",  "Left Trigger: Galloping",  "Adaptive Trigger", "/haptic/dualsense/trigger/left/galloping",  "dualsense_trigger_left_galloping",  true);
    add("ds_trigger_right_galloping", "Right Trigger: Galloping", "Adaptive Trigger", "/haptic/dualsense/trigger/right/galloping", "dualsense_trigger_right_galloping", true);
    add("ds_trigger_left_machine",    "Left Trigger: Machine",    "Adaptive Trigger", "/haptic/dualsense/trigger/left/machine",    "dualsense_trigger_left_machine",    true);
    add("ds_trigger_right_machine",   "Right Trigger: Machine",   "Adaptive Trigger", "/haptic/dualsense/trigger/right/machine",   "dualsense_trigger_right_machine",   true);
    add("ds_trigger_left_off",        "Left Trigger: Off",        "Adaptive Trigger", "/haptic/dualsense/trigger/left/off",        "dualsense_trigger_left_off",        true);
    add("ds_trigger_right_off",       "Right Trigger: Off",       "Adaptive Trigger", "/haptic/dualsense/trigger/right/off",       "dualsense_trigger_right_off",       true);

    // -- Rumble (simple gamepad) ---------------------------------------------
    // Addressed through the mapping profile, not matched by id in code.
    add("rumble_left",  "Rumble Left Motor",  "Rumble", "/rumble/left",  "rumble_left",  false);
    add("rumble_right", "Rumble Right Motor", "Rumble", "/rumble/right", "rumble_right", false);

    return fields;
}

inline const std::vector<FieldDescriptor>& OutputFields() {
    static const std::vector<FieldDescriptor> fields = BuildOutputFields();
    return fields;
}

inline const std::vector<FieldDescriptor>& InputFields() {
    static const std::vector<FieldDescriptor> fields = BuildInputFields();
    return fields;
}

inline bool IsSystemField(std::string_view id) {
    for (const auto& fd : OutputFields())
        if (fd.id == id) return fd.isSystem;
    for (const auto& fd : InputFields())
        if (fd.id == id) return fd.isSystem;
    return false;
}

} // namespace BuiltinFieldCatalog
