// OpenComposite's aim poses (src/OcAimCore.h): the layout OCU publishes, and the checks a hand's pose passes before the
// laser points with it. Exit 0 when every check passes.
#include "OcAimCore.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace A = Magelight::OcAim;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    // A hand at (x, y, z), pitched `deg` about its own X (positive tips -Z up), as OCU writes it: rows of a 3x4
    // row-major matrix, translation in column 3.
    A::Mat34 Pose(float x, float y, float z, float deg)
    {
        const float r = deg * 3.14159265f / 180.0f, c = std::cos(r), s = std::sin(r);
        A::Mat34 m{};
        m.m[0][0] = 1.0f;
        m.m[1][1] = c;  m.m[1][2] = -s;
        m.m[2][1] = s;  m.m[2][2] = c;
        m.m[0][3] = x;  m.m[1][3] = y;  m.m[2][3] = z;
        return m;
    }
}

int main()
{
    // OCU's struct as its compiler lays it out: two 48-byte matrices, then the two flags.
    struct OcuOcAimPoseData { float matrix[2][3][4]; bool valid[2]; };
    Check(sizeof(OcuOcAimPoseData) == sizeof(A::Poses), "the mirror is OCU's size");
    Check(offsetof(OcuOcAimPoseData, valid) == offsetof(A::Poses, valid), "the flags sit where OCU puts them");
    {
        OcuOcAimPoseData ocu{};
        ocu.matrix[1][2][3] = 7.0f;   // right hand, z
        ocu.valid[1] = true;
        A::Poses p{};
        std::memcpy(&p, &ocu, sizeof(p));
        Check(p.matrix[1].m[2][3] == 7.0f && p.valid[1] && !p.valid[0], "[1] is the right hand, read through the mirror");
    }

    const float hand[3] = { 0.2f, 1.1f, -0.3f };
    A::Poses p{};
    p.matrix[0] = Pose(0.2f, 1.1f, -0.3f, 0.0f);
    p.matrix[1] = Pose(0.25f, 1.05f, -0.35f, -35.0f);
    p.valid[0] = true;
    p.valid[1] = true;
    Check(A::Check(p, 0, hand) == A::Reject::None, "a level pose at the hand is used");
    Check(A::Check(p, 1, hand) == A::Reject::None, "a tilted pose a few cm from the hand is used");

    // The ray is -Z: a level pose points along -Z of the universe, as IntersectQuad reads it.
    Check(-p.matrix[0].m[2][2] < -0.99f && std::fabs(p.matrix[0].m[1][2]) < 1e-6f, "a level aim pose points along -Z");

    {
        A::Poses q = p;
        q.valid[1] = false;
        Check(A::Check(q, 1, hand) == A::Reject::NotValid, "a hand marked not valid is not used");
        Check(A::Check(q, 0, hand) == A::Reject::None, "the other hand still is");
    }
    {
        A::Poses q = p;
        q.matrix[0].m[1][2] = std::numeric_limits<float>::quiet_NaN();
        Check(A::Check(q, 0, hand) == A::Reject::NotFinite, "a NaN is not used");
        q = p;
        q.matrix[0].m[0][3] = std::numeric_limits<float>::infinity();
        Check(A::Check(q, 0, hand) == A::Reject::NotFinite, "an infinite position is not used");
    }
    {
        A::Poses q = p;
        q.matrix[0] = A::Mat34{};   // all zero: what an OCU that never wrote this hand holds
        q.valid[0] = true;
        Check(A::Check(q, 0, hand) == A::Reject::NotRotation, "a zero matrix is not used");
        q = p;
        for (auto& row : q.matrix[0].m) { row[0] *= 2.0f; row[1] *= 2.0f; row[2] *= 2.0f; }
        Check(A::Check(q, 0, hand) == A::Reject::NotRotation, "a scaled matrix is not used");
        q = p;
        q.matrix[0].m[0][2] = q.matrix[0].m[0][0];   // forward copied from right: half written
        q.matrix[0].m[1][2] = q.matrix[0].m[1][0];
        q.matrix[0].m[2][2] = q.matrix[0].m[2][0];
        Check(A::Check(q, 0, hand) == A::Reject::NotRotation, "two columns the same are not used");
    }
    {
        // The same hand in another universe: the seated origin sits at the head, about 1.6 m above the standing one.
        A::Poses q = p;
        q.matrix[0].m[1][3] -= 1.6f;
        Check(A::Check(q, 0, hand) == A::Reject::FarFromHand, "a pose 1.6 m from the hand is not used");
        q = p;
        q.matrix[0].m[0][3] += 0.45f;
        Check(A::Check(q, 0, hand) == A::Reject::None, "0.45 m from the hand (a fast swing) is used");
    }
    Check(A::Check(p, 2, hand) == A::Reject::NotValid && A::Check(p, -1, hand) == A::Reject::NotValid,
          "a hand index outside 0..1 is not valid");

    std::printf("%s\n", g_fails == 0 ? "ALL PASSED" : "FAILED");
    return g_fails == 0 ? 0 : 1;
}
