#pragma once
// OpenComposite Unleashed's aim poses, as it publishes them for UI hosts (its DrvOpenXR/XrBackend.cpp, read the same
// way by PrismaUI): the window property OC_AIM_POSES on the game's first visible window holds the address of an
// OcAimPoseData in its openvr_api.dll. Each hand's matrix is OpenXR's /input/aim/pose with OCU's own laser
// calibration applied: origin at the pointer, -Z the way the hand points, the ray convention IntersectQuad uses. It
// is written only inside IVRSystem::GetDeviceToAbsoluteTrackingPose, in the universe that call asks for.
//
// std only: tools/ocaim-test runs it on the desktop.

#include <cmath>
#include <cstddef>

namespace Magelight::OcAim {

    // vr::HmdMatrix34_t's layout (Laser.cpp asserts the two match).
    struct Mat34 { float m[3][4]; };

    // OCU's OcAimPoseData, member for member.
    struct Poses {
        Mat34 matrix[2];   // [0] left, [1] right
        bool  valid[2];
    };
    static_assert(offsetof(Poses, valid) == 96 && sizeof(Poses) == 100, "OCU's OcAimPoseData layout");

    // Why a hand's pose is not used this frame. Absent: the property is not on any of the game's windows (an
    // OpenComposite that does not publish it, or one whose input actions have not loaded yet).
    enum class Reject : int { None = 0, Absent, NotValid, NotFinite, NotRotation, FarFromHand };

    // An aim origin farther than this from the controller's own pose is in another universe, or stale.
    inline constexpr float kMaxFromHandM = 0.5f;

    // `handPos`: the controller's position this frame, in the universe the poses were asked for.
    inline Reject Check(const Poses& p, int hand, const float handPos[3])
    {
        if (hand < 0 || hand > 1 || !p.valid[hand]) return Reject::NotValid;
        const Mat34& a = p.matrix[hand];
        for (const auto& row : a.m)
            for (float f : row)
                if (!std::isfinite(f)) return Reject::NotFinite;
        // The 3x3 part must be a rotation: unit columns at right angles. A pose caught half written fails here.
        auto dot = [&](int i, int j) { return a.m[0][i] * a.m[0][j] + a.m[1][i] * a.m[1][j] + a.m[2][i] * a.m[2][j]; };
        for (int i = 0; i < 3; ++i) {
            if (std::fabs(dot(i, i) - 1.0f) > 0.05f) return Reject::NotRotation;
            if (std::fabs(dot(i, (i + 1) % 3)) > 0.05f) return Reject::NotRotation;
        }
        const float dx = a.m[0][3] - handPos[0], dy = a.m[1][3] - handPos[1], dz = a.m[2][3] - handPos[2];
        if (dx * dx + dy * dy + dz * dz > kMaxFromHandM * kMaxFromHandM) return Reject::FarFromHand;
        return Reject::None;
    }

    inline const char* RejectName(Reject r)
    {
        switch (r) {
        case Reject::None:        return "used";
        case Reject::Absent:      return "not published";
        case Reject::NotValid:    return "marked not valid";
        case Reject::NotFinite:   return "not finite";
        case Reject::NotRotation: return "not a rotation";
        case Reject::FarFromHand: return "more than 0.5 m from the controller";
        }
        return "?";
    }

}  // namespace Magelight::OcAim
