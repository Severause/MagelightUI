// The game's controls while a page holds UI mode (Game.h), on Skyrim.

#include "Game.h"
#include "MagelightLog.h"

namespace Magelight::Game
{
    // The engine's input-context stack, bottom to top, in ControlMap's numbering (0 gameplay, 1 menu mode); the top
    // one names the user events the engine gives buttons. For the gamepad trace only: read without a lock, in the
    // input dispatch that reads the same array to name the batch's events (a menu push can tear it, never crash it).
    std::string InputContextStackText()
    {
        auto* cm = RE::ControlMap::GetSingleton();
        if (!cm) return "none";
        std::string s;
        for (const auto c : cm->GetRuntimeData().contextPriorityStack) {
            if (!s.empty()) s += ',';
            s += std::to_string(static_cast<int>(c));
        }
        return s.empty() ? "empty" : s;
    }

    // The control set UI mode suspends (true) or gives back (false). The suspend is storeState=false, a transient
    // toggle that can never bake into a save; Console stays reachable as an escape hatch. Fighting is suspended only
    // without the focus menu: the engine sheathes drawn weapons and puts readied spells away the moment
    // fighting goes off, and the focus menu's menu context already keeps attack and block from the game. The
    // suspend takes only the controls that are on, and the give-back turns on only what it took
    // (s_suspendedControls), so a control another mod switched off before UI mode stays off after it. An entry
    // while a controls hold still has them adds to the set rather than replacing it: they are off by then.
    // The game also keeps copies of the controls that it writes back later, and a copy made while UI mode holds them
    // has them off. The shared one (sitting, crafting menus, the player's life state): the give-back turns them on in
    // it too (storeState=true) when it was made or changed during the hold, never in one from before it, which may
    // have them off for a reason of its own. The free camera's own copy: WatchFreeCameraCopy. All of it game thread.
    using ControlBits = std::underlying_type_t<RE::ControlMap::UEFlag>;
    static std::atomic<ControlBits> s_suspendedControls{ 0 };
    static std::atomic<ControlBits> s_freeCamCopyTaken{ 0 };   // the controls a free camera's copy has off because of a hold
    static bool        s_freeCamOnAtHold = false;              // a free camera is on, and the hold has seen it
    static ControlBits s_storedAtHold = 0;                     // the shared copy as the hold found it

    // Flat only: VR has no free camera state.
    static bool FreeCameraOn()
    {
        if (REL::Module::IsVR()) return false;
        const auto* cam = RE::PlayerCamera::GetSingleton();
        return cam && cam->IsInFreeCameraMode();
    }

    static void SetGameControlsSuspended(RE::ControlMap* cm, bool suspend, bool fightingToo)
    {
        using UEFlag = RE::ControlMap::UEFlag;
        auto& rt = cm->GetRuntimeData();
        if (suspend) {
            // Scoped enum without a free operator| — combine the bits directly.
            auto bits = std::to_underlying(UEFlag::kMovement) | std::to_underlying(UEFlag::kLooking) |
                        std::to_underlying(UEFlag::kActivate) | std::to_underlying(UEFlag::kMenu) |
                        std::to_underlying(UEFlag::kPOVSwitch) | std::to_underlying(UEFlag::kWheelZoom);
            if (fightingToo) bits |= std::to_underlying(UEFlag::kFighting);
            const auto enabled = rt.enabledControls.underlying();
            const auto take = bits & enabled;
            ControlBits owed = 0;
            if (!s_suspendedControls.load()) {
                s_freeCamOnAtHold = FreeCameraOn();
                s_storedAtHold = rt.storedControls.underlying();
                // A free camera that has already written back a copy from an earlier hold left these off: this hold
                // owes them, so its give-back turns them on.
                if (!s_freeCamOnAtHold) owed = s_freeCamCopyTaken.exchange(0) & bits & ~enabled;
            }
            s_suspendedControls.fetch_or(take | owed);
            if (take) cm->ToggleControls(static_cast<UEFlag>(take), false, false);
        } else if (const auto taken = s_suspendedControls.exchange(0)) {
            // A free camera started during the hold copied them off: WatchFreeCameraCopy gives them back at its exit.
            if (FreeCameraOn()) {
                if (!s_freeCamOnAtHold) s_freeCamCopyTaken.fetch_or(taken);
            } else {
                s_freeCamCopyTaken.fetch_and(~taken);   // given back here
            }
            const auto stored = rt.storedControls.underlying();
            const bool intoCopy = stored != std::to_underlying(UEFlag::kInvalid) && stored != s_storedAtHold;
            cm->ToggleControls(static_cast<UEFlag>(taken), true, intoCopy);
        }
    }

    // The free camera copies the controls on entry and writes the copy back on exit (OStim turns it on for its
    // scenes), so one that starts while UI mode holds them would turn them off again after UI mode gave them back.
    // Notes such an entry while the hold lasts; once the camera has left, the hold gives those controls back, or
    // with UI mode gone this turns on the ones still off. A camera that leaves during the hold also wrote back the
    // controls from before it: the page holds again the ones that came back on, and drops the ones its copy had off
    // for another reason. Game thread; GameBookkeeping posts it a few times a second while there is work.
    void WatchFreeCameraCopy()
    {
        auto* cm = RE::ControlMap::GetSingleton();
        if (!cm) return;
        const bool freeCam = FreeCameraOn();
        if (const auto held = s_suspendedControls.load()) {
            if (freeCam && !s_freeCamOnAtHold) {
                s_freeCamCopyTaken.fetch_or(held);
                s_freeCamOnAtHold = true;
            } else if (!freeCam && s_freeCamOnAtHold) {
                s_freeCamOnAtHold = false;
                const auto enabled = cm->GetRuntimeData().enabledControls.underlying();
                const auto owed = s_freeCamCopyTaken.exchange(0);
                const auto keep = (held & (enabled | owed)) | (owed & ~enabled);
                s_suspendedControls.store(keep);
                if (const auto relive = keep & enabled)
                    cm->ToggleControls(static_cast<RE::ControlMap::UEFlag>(relive), false, false);
            }
            return;
        }
        if (freeCam) return;
        if (const auto taken = s_freeCamCopyTaken.exchange(0)) {
            const auto off = taken & ~cm->GetRuntimeData().enabledControls.underlying();
            if (off) {
                cm->ToggleControls(static_cast<RE::ControlMap::UEFlag>(off), true, true);
                Log::info("Magelight: controls 0x{:X} given back after the free camera's exit (its copy was "
                                "made while a page held them)", off);
            }
        }
    }

    void SuspendControls(bool suspend, bool fightingToo)
    {
        if (auto* cm = RE::ControlMap::GetSingleton()) SetGameControlsSuspended(cm, suspend, fightingToo);
    }

    bool ControlsWatchDue() { return s_suspendedControls.load() || s_freeCamCopyTaken.load(); }

    void ForgetFreeCameraCopy() { s_freeCamCopyTaken.store(0); }
}
