// Tests for the reverse mapping lookup (Mappers/InputMapping/MappedFields.h).

#include <gtest/gtest.h>

#include "Mappers/InputMapping/MappedFields.h"

using namespace InputMapping;
using Kind = InputDisplay::InputKind;
using Ids = std::vector<std::string>;

namespace {
InputSource Axis(SDL_JoystickID dev, int axis) {
    InputSource s;
    s.instance_id = dev;
    s.axisIndex = axis;
    return s;
}
} // namespace

TEST(MappedFields, AxisThroughDirectMixAndThreshold) {
    MappingProfile p;
    p.outputToInput["steer"] = Axis(1, 0);
    p.channelMixes.push_back({"rudder", {{Axis(1, 0), 1.f}, {Axis(1, 0), -1.f}}, true});
    AnalogToDigitalMapping a2d;
    a2d.source = Axis(1, 0);
    a2d.target_field_id = "flag";
    p.analogToDigitalMappings.push_back(a2d);

    EXPECT_EQ(FindMappedFields(p, 1, Kind::Axis, 0, 0), (Ids{"steer", "rudder", "flag"}));
    EXPECT_TRUE(FindMappedFields(p, 2, Kind::Axis, 0, 0).empty());
    EXPECT_TRUE(FindMappedFields(p, 1, Kind::Axis, 1, 0).empty());
    EXPECT_TRUE(FindMappedFields(p, 1, Kind::Button, 0, 0).empty());
}

TEST(MappedFields, ButtonsAndHatDirections) {
    MappingProfile p;
    ButtonToDigitalMapping button;
    button.instance_id = 1;
    button.button_index = 0;
    button.target_field_id = "fire";
    p.digitalMappings.push_back(button);
    ButtonToAnalogMapping hat;
    hat.instance_id = 1;
    hat.hat_index = 0;
    hat.hat_mask = SDL_HAT_UP;
    hat.target_output_name = "trim";
    p.buttonMappings.push_back(hat);

    EXPECT_EQ(FindMappedFields(p, 1, Kind::Button, 0, 0), Ids{"fire"});
    EXPECT_EQ(FindMappedFields(p, 1, Kind::Hat, 0, SDL_HAT_UP), Ids{"trim"});
    EXPECT_TRUE(FindMappedFields(p, 1, Kind::Hat, 0, SDL_HAT_DOWN).empty());
}

TEST(MappedFields, UnboundEntriesNeverMatch) {
    MappingProfile p;
    p.digitalMappings.push_back({});
    p.outputToInput["steer"] = {};
    EXPECT_TRUE(FindMappedFields(p, 0, Kind::Button, -1, 0).empty());
    EXPECT_TRUE(FindMappedFields(p, 0, Kind::Axis, -1, 0).empty());
}
