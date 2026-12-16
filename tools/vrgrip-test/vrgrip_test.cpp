// When a VR controller's grip is held (src/VRGripCore.h): the button on every controller, the legacy axis beside it
// on all but the Index, and the Magelight.json override. Exit 0 when every check passes.
#include "VRGripCore.h"

#include <cstdio>

namespace G = Magelight::VRGrip;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }
}

int main()
{
    using R = G::AxisRule;

    Check(!G::AxisCounts(R::Auto, "knuckles"), "auto: the Index's grip axis does not count");
    Check(G::AxisCounts(R::Auto, "oculus_touch"), "auto: a Touch controller's grip axis counts");
    Check(G::AxisCounts(R::Auto, "vive_controller"), "auto: a wand's grip axis counts");
    Check(G::AxisCounts(R::Auto, ""), "auto: an unknown controller's grip axis counts");
    Check(G::AxisCounts(R::Auto, "Knuckles"), "auto: the type is matched exactly");
    Check(!G::AxisCounts(R::Auto, "", "{indexcontroller}valve_controller_knu_1_0_left"), "auto: no type, an Index render model: does not count");
    Check(G::AxisCounts(R::Auto, "", "oculus_cv1_controller_left"), "auto: no type, another render model: counts");
    Check(G::AxisCounts(R::Auto, "oculus_touch", "{indexcontroller}valve_controller_knu_1_0_left"), "auto: the type decides before the render model");
    Check(G::AxisCounts(R::Always, "knuckles"), "gripAxis true: the Index's axis counts");
    Check(!G::AxisCounts(R::Never, "oculus_touch"), "gripAxis false: no axis counts");

    // Fingers resting on an Index handle: the axis is full, the button is up.
    const bool index = G::AxisCounts(R::Auto, "knuckles");
    Check(!G::Held(false, 1.0f, index), "Index: fingers on the handle are not a grip");
    Check(G::Held(true, 1.0f, index), "Index: a squeeze is a grip");
    Check(G::Held(true, 0.0f, index), "Index: the button alone is a grip");

    // A controller whose grip reports only as an axis.
    const bool touch = G::AxisCounts(R::Auto, "oculus_touch");
    Check(G::Held(false, 0.8f, touch), "Touch: the axis past half is a grip");
    Check(!G::Held(false, 0.5f, touch), "Touch: the axis at half is not");
    Check(!G::Held(false, 0.2f, touch), "Touch: a light pull is not");
    Check(G::Held(true, 0.0f, touch), "Touch: the button alone is a grip");

    std::printf("%s\n", g_fails == 0 ? "ALL PASSED" : "FAILED");
    return g_fails == 0 ? 0 : 1;
}
