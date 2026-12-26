#pragma once
// Which controller buttons a VR controls hold waits for (docs/VR_PRESENTER.md section 6): the rule that joins the
// two readings of them, the VR runtime's and the game's.
//
// The runtime's reading (bit hand*6+i, hand 0 the left controller) is the controllers themselves, read once a frame
// at Present. The engine's (hand 0 the game's secondary hand, which is the right controller in left-handed mode) is
// the game's button events, which can lag the hand both ways:
// - a press reaches the game before the runtime's next reading, and a page closed on that press (B/Y) exits before
//   that reading, so only the engine half has it;
// - a release can come late: under OpenComposite Unleashed the game reported the trigger's release only once the
//   paused focus menu had closed, and the hold keeps that menu open until it sees the release, so every hold ran to
//   its 1.5 s limit (1.12.6 field log).
// So while the runtime reads every controller, an engine bit counts only until the runtime has read once since its
// press, and after that only while the runtime reads that button down on either controller (either, since which
// controller the game's hand is depends on its handedness, which the host does not read). With the runtime's reading
// missing, the engine half counts as it is.
//
// std only: tools/heldbuttons-test runs it on the desktop.

#include <cstdint>

namespace Magelight::HeldButtonsCore {

    inline constexpr int kButtonsPerHand = 6;
    inline constexpr int kBits = 2 * kButtonsPerHand;
    inline constexpr std::uint32_t kHandMask = (1u << kButtonsPerHand) - 1;

    // A reading of every controller older than this counts as missing.
    inline constexpr std::uint64_t kRuntimeStaleMs = 250;

    // Whether the runtime's reading is live: its last complete read (0 = none yet) is at most kRuntimeStaleMs old.
    inline bool RuntimeLive(std::uint64_t lastCompleteReadMs, std::uint64_t nowMs)
    {
        return lastCompleteReadMs != 0 && nowMs >= lastCompleteReadMs && nowMs - lastCompleteReadMs <= kRuntimeStaleMs;
    }

    // Each button the runtime reads down on either controller, on both hands' bits.
    inline std::uint32_t OnEitherHand(std::uint32_t runtime)
    {
        const std::uint32_t buttons = (runtime | (runtime >> kButtonsPerHand)) & kHandMask;
        return buttons | (buttons << kButtonsPerHand);
    }

    // The engine bits that count. `enginePressMs[i]` is when bit i last went down, `lastCompleteReadMs` the runtime's
    // last read of every controller, `runtimeLive` RuntimeLive's answer for it.
    inline std::uint32_t EngineCounts(std::uint32_t engine, const std::uint64_t (&enginePressMs)[kBits],
                                      std::uint32_t runtime, std::uint64_t lastCompleteReadMs, bool runtimeLive)
    {
        if (!runtimeLive) return engine;
        const std::uint32_t confirmed = OnEitherHand(runtime);
        std::uint32_t out = 0;
        for (int i = 0; i < kBits; ++i) {
            const std::uint32_t bit = 1u << i;
            if (!(engine & bit)) continue;
            // A press at the read's own millisecond may have come after it: counted.
            if (enginePressMs[i] >= lastCompleteReadMs || (confirmed & bit)) out |= bit;
        }
        return out;
    }

}  // namespace Magelight::HeldButtonsCore
