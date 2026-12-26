// Which buttons a VR controls hold waits for (src/HeldButtonsCore.h): the engine half against the runtime's reading,
// including the two field cases, a late release under OpenComposite and a press the runtime has not read yet.
// Exit 0 when every check passes.
#include "HeldButtonsCore.h"

#include <cstdint>
#include <cstdio>

namespace H = Magelight::HeldButtonsCore;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    // kHeldButtons order: 0 grip, 1 trigger, 2 B/Y, 3 A/X, 4 stick click, 5 touchpad; hand 1 adds 6.
    constexpr std::uint32_t Bit(int hand, int button) { return 1u << (hand * H::kButtonsPerHand + button); }
    constexpr int kTrigger = 1, kBY = 2;
}

int main()
{
    // RuntimeLive.
    Check(!H::RuntimeLive(0, 5000), "no complete read yet: the runtime's reading is missing");
    Check(H::RuntimeLive(1000, 1000), "a read this millisecond is live");
    Check(H::RuntimeLive(1000, 1250), "a read 250 ms old is live");
    Check(!H::RuntimeLive(1000, 1251), "a read 251 ms old is missing");
    Check(!H::RuntimeLive(2000, 1000), "a read stamped after now (another thread's clock read) counts as missing");

    // OnEitherHand.
    Check(H::OnEitherHand(Bit(0, kTrigger)) == (Bit(0, kTrigger) | Bit(1, kTrigger)), "left trigger: both hands' trigger bits");
    Check(H::OnEitherHand(Bit(1, kBY)) == (Bit(0, kBY) | Bit(1, kBY)), "right B/Y: both hands' B/Y bits");
    Check(H::OnEitherHand(0) == 0, "nothing down: nothing");

    std::uint64_t press[H::kBits] = {};

    // The OpenComposite field case: the game's trigger was pressed long before the exit and still reads as held, while
    // the runtime has read the controllers since and reads it up.
    press[6 + kTrigger] = 1000;
    Check(H::EngineCounts(Bit(1, kTrigger), press, 0, 5000, true) == 0,
          "late release: a trigger the runtime has read up since its press does not count");
    // The same with the runtime's reading missing (no complete read for 250 ms): the engine half counts as it is.
    Check(H::EngineCounts(Bit(1, kTrigger), press, 0, 5000, false) == Bit(1, kTrigger),
          "runtime reading missing: the engine's trigger counts");
    // The runtime reads the trigger down on either controller: it counts (handedness is not read).
    Check(H::EngineCounts(Bit(1, kTrigger), press, Bit(1, kTrigger), 5000, true) == Bit(1, kTrigger),
          "runtime reads the same trigger down: it counts");
    Check(H::EngineCounts(Bit(1, kTrigger), press, Bit(0, kTrigger), 5000, true) == Bit(1, kTrigger),
          "left-handed mode: the runtime's other controller reads the trigger down: it counts");
    Check(H::EngineCounts(Bit(1, kTrigger), press, Bit(1, kBY), 5000, true) == 0,
          "the runtime reads only another button down: the trigger does not count");

    // The B/Y close: the game saw B go down after the runtime's last read, and the page exits before the next one.
    press[6 + kBY] = 5010;
    Check(H::EngineCounts(Bit(1, kBY), press, 0, 5000, true) == Bit(1, kBY),
          "fresh press: a B the runtime has not read since it went down counts");
    press[6 + kBY] = 5000;
    Check(H::EngineCounts(Bit(1, kBY), press, 0, 5000, true) == Bit(1, kBY),
          "a press at the read's own millisecond counts");
    // The next frame the runtime reads B down: still counts; once it reads B up, it stops counting even if the game's
    // release has not come.
    Check(H::EngineCounts(Bit(1, kBY), press, Bit(1, kBY), 5016, true) == Bit(1, kBY),
          "after the runtime's read, B counts while the runtime reads it down");
    Check(H::EngineCounts(Bit(1, kBY), press, 0, 5032, true) == 0,
          "after the runtime reads B up, the game's held B no longer counts");

    // Bits are judged one by one.
    press[0 + kTrigger] = 9000;   // left (secondary) trigger, fresh
    press[6 + kTrigger] = 1000;   // right (primary) trigger, stale
    Check(H::EngineCounts(Bit(0, kTrigger) | Bit(1, kTrigger), press, 0, 8000, true) == Bit(0, kTrigger),
          "two triggers: only the fresh one counts");
    Check(H::EngineCounts(0, press, ~0u, 8000, true) == 0, "nothing held in the engine: nothing counts");

    std::printf("%s (%d failed)\n", g_fails ? "FAILED" : "ALL PASSED", g_fails);
    return g_fails ? 1 : 0;
}
