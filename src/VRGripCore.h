#pragma once
// Whether a VR controller's grip is held, from the legacy controller state.
//
// The grip reports as a button, and on some controllers also or only as legacy axis 2. On an Index controller the
// button is the squeeze (the force sensor past the binding's threshold) and the axis, where a binding puts the grip's
// pull on it (VRIK's does), rises from fingers resting on the handle: counted as the grip, every re-grip of the hand
// grabs or recentres a page and satisfies a chord's grip.
//
// std only: tools/vrgrip-test runs it on the desktop.

#include <string_view>

namespace Magelight::VRGrip {

    // Magelight.json "vr": { "gripAxis": "auto" | true | false }.
    enum class AxisRule : int { Auto = 0, Never = 1, Always = 2 };

    // An Index controller: its Prop_ControllerType_String, and what its render model's name holds
    // ("{indexcontroller}valve_controller_knu_1_0_left").
    inline constexpr std::string_view kIndexControllerType = "knuckles";
    inline constexpr std::string_view kIndexRenderModelPart = "valve_controller_knu";

    // By the controller type; by the render model's name only where the runtime gave no type.
    inline bool IsIndex(std::string_view controllerType, std::string_view renderModel)
    {
        if (!controllerType.empty()) return controllerType == kIndexControllerType;
        return renderModel.find(kIndexRenderModelPart) != std::string_view::npos;
    }

    // Whether this controller's grip axis counts as the grip. A controller the runtime names in neither way counts
    // it, as every controller did before the rule.
    inline bool AxisCounts(AxisRule rule, std::string_view controllerType, std::string_view renderModel = {})
    {
        if (rule == AxisRule::Never) return false;
        if (rule == AxisRule::Always) return true;
        return !IsIndex(controllerType, renderModel);
    }

    inline constexpr float kAxisHeld = 0.5f;

    inline bool Held(bool button, float axis, bool axisCounts)
    {
        return button || (axisCounts && axis > kAxisHeld);
    }

}  // namespace Magelight::VRGrip
