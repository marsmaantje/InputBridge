# InputBridge haptic command reference

<!-- Generated from src/Network/HapticFieldTable.h. Do not edit by hand. -->

All paths are the built-in defaults. A path can be changed per field in the Protocols editor.
The first argument is always the virtual device id. The `slot` argument is required wherever it is listed, also on subchannel paths, and is the one that is used.

| OSC path | Type string | Arguments | WebSocket `effect` | Notes |
| --- | --- | --- | --- | --- |
| `/haptic/rumble` | `iiffi` | `id`, `slot`, `low_freq`, `high_freq`, `duration_ms` | `rumble` | Rumble with a low and a high frequency motor. |
| `/haptic/constant` | `iifi` | `id`, `slot`, `strength`, `duration_ms` | `constant` | Constant force effect. |
| `/haptic/periodic` | `iiififfii` | `id`, `slot`, `wave_type`, `strength`, `period`, `magnitude`, `offset`, `phase`, `duration_ms` | `periodic` | Periodic force. wave_type: 0 Sine, 1 Square, 2 Triangle, 3 SawtoothUp, 4 SawtoothDown. |
| `/haptic/periodic` | `iififfii` | `id`, `slot`, `strength`, `period`, `magnitude`, `offset`, `phase`, `duration_ms` | `periodic` | Periodic force without wave_type (always Sine). (legacy layout) |
| `/haptic/condition` | `iiiffffffi` | `id`, `slot`, `ctype`, `right_sat`, `left_sat`, `right_coeff`, `left_coeff`, `deadband`, `center`, `duration_ms` | `condition` | Condition effect. ctype: 0 Spring, 1 Damper, 2 Inertia, 3 Friction. |
| `/haptic/gain` | `ii` | `id`, `gain` | `gain` | Global gain of the device, 0..100. No slot, no subchannel form. |
| `/haptic/xbox/trigger` | `iiii` | `id`, `left_intensity`, `right_intensity`, `duration_ms` | `xbox_trigger` | Xbox impulse trigger. |
| `/haptic/dualsense/trigger/left/feedback` | `iii` | `id`, `position`, `strength` | `dualsense_trigger` + `effect_type` `feedback` | Adaptive trigger: feedback. |
| `/haptic/dualsense/trigger/right/feedback` | `iii` | `id`, `position`, `strength` | `dualsense_trigger` + `effect_type` `feedback` | Adaptive trigger: feedback. |
| `/haptic/dualsense/trigger/left/weapon` | `iiii` | `id`, `start_position`, `end_position`, `strength` | `dualsense_trigger` + `effect_type` `weapon` | Adaptive trigger: weapon. |
| `/haptic/dualsense/trigger/right/weapon` | `iiii` | `id`, `start_position`, `end_position`, `strength` | `dualsense_trigger` + `effect_type` `weapon` | Adaptive trigger: weapon. |
| `/haptic/dualsense/trigger/left/vibration` | `iiii` | `id`, `position`, `amplitude`, `frequency` | `dualsense_trigger` + `effect_type` `vibration` | Adaptive trigger: vibration. |
| `/haptic/dualsense/trigger/right/vibration` | `iiii` | `id`, `position`, `amplitude`, `frequency` | `dualsense_trigger` + `effect_type` `vibration` | Adaptive trigger: vibration. |
| `/haptic/dualsense/trigger/left/slope_feedback` | `iiiii` | `id`, `start_position`, `end_position`, `start_strength`, `end_strength` | `dualsense_trigger` + `effect_type` `slope_feedback` | Adaptive trigger: slope feedback. |
| `/haptic/dualsense/trigger/right/slope_feedback` | `iiiii` | `id`, `start_position`, `end_position`, `start_strength`, `end_strength` | `dualsense_trigger` + `effect_type` `slope_feedback` | Adaptive trigger: slope feedback. |
| `/haptic/dualsense/trigger/left/multi_position_feedback` | `iiiiiiiiiii` | `id`, `strength_0`, `strength_1`, `strength_2`, `strength_3`, `strength_4`, `strength_5`, `strength_6`, `strength_7`, `strength_8`, `strength_9` | `dualsense_trigger` + `effect_type` `multi_position_feedback` | Adaptive trigger: multi position feedback (ten strengths). |
| `/haptic/dualsense/trigger/right/multi_position_feedback` | `iiiiiiiiiii` | `id`, `strength_0`, `strength_1`, `strength_2`, `strength_3`, `strength_4`, `strength_5`, `strength_6`, `strength_7`, `strength_8`, `strength_9` | `dualsense_trigger` + `effect_type` `multi_position_feedback` | Adaptive trigger: multi position feedback (ten strengths). |
| `/haptic/dualsense/trigger/left/multi_position_vibration` | `iiiiiiiiiiii` | `id`, `frequency`, `amplitude_0`, `amplitude_1`, `amplitude_2`, `amplitude_3`, `amplitude_4`, `amplitude_5`, `amplitude_6`, `amplitude_7`, `amplitude_8`, `amplitude_9` | `dualsense_trigger` + `effect_type` `multi_position_vibration` | Adaptive trigger: multi position vibration (one frequency, ten amplitudes). |
| `/haptic/dualsense/trigger/right/multi_position_vibration` | `iiiiiiiiiiii` | `id`, `frequency`, `amplitude_0`, `amplitude_1`, `amplitude_2`, `amplitude_3`, `amplitude_4`, `amplitude_5`, `amplitude_6`, `amplitude_7`, `amplitude_8`, `amplitude_9` | `dualsense_trigger` + `effect_type` `multi_position_vibration` | Adaptive trigger: multi position vibration (one frequency, ten amplitudes). |
| `/haptic/dualsense/trigger/left/bow` | `iiiii` | `id`, `start_position`, `end_position`, `strength`, `snap_force` | `dualsense_trigger` + `effect_type` `bow` | Adaptive trigger: bow. |
| `/haptic/dualsense/trigger/right/bow` | `iiiii` | `id`, `start_position`, `end_position`, `strength`, `snap_force` | `dualsense_trigger` + `effect_type` `bow` | Adaptive trigger: bow. |
| `/haptic/dualsense/trigger/left/galloping` | `iiiiii` | `id`, `start_position`, `end_position`, `first_foot`, `second_foot`, `frequency` | `dualsense_trigger` + `effect_type` `galloping` | Adaptive trigger: galloping. |
| `/haptic/dualsense/trigger/right/galloping` | `iiiiii` | `id`, `start_position`, `end_position`, `first_foot`, `second_foot`, `frequency` | `dualsense_trigger` + `effect_type` `galloping` | Adaptive trigger: galloping. |
| `/haptic/dualsense/trigger/left/machine` | `iiiiiii` | `id`, `start_position`, `end_position`, `amplitude_a`, `amplitude_b`, `frequency`, `period` | `dualsense_trigger` + `effect_type` `machine` | Adaptive trigger: machine. |
| `/haptic/dualsense/trigger/right/machine` | `iiiiiii` | `id`, `start_position`, `end_position`, `amplitude_a`, `amplitude_b`, `frequency`, `period` | `dualsense_trigger` + `effect_type` `machine` | Adaptive trigger: machine. |
| `/haptic/dualsense/trigger/left/off` | `i` | `id` | `dualsense_trigger` + `effect_type` `off` | Adaptive trigger: off. Takes the device id only. |
| `/haptic/dualsense/trigger/right/off` | `i` | `id` | `dualsense_trigger` + `effect_type` `off` | Adaptive trigger: off. Takes the device id only. |

## Subchannel paths

`/haptic/<effect>/<slot>` with effect `rumble`, `constant`, `periodic` or `condition` and a non-negative integer slot. The arguments are identical to the fixed path. Use it for hosts that deliver only one message per path per frame (for example Resonite). `/haptic/gain` has no subchannel form.

## Device notes

- **Wii Remote:** Wii rumble is faked by rapidly turning it on and off, so Bluetooth timing issues make it inconsistent.
