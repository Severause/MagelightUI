// Fallout 4 has no VR presenter: the host's interface to one (src/MagelightVR.h), answering as a flat game.

#include "MagelightVR.h"

namespace Magelight::VR
{
    void Configure(const Settings&) {}
    bool MirrorEnabled() { return true; }
    bool SuppressRuntimeLaser() { return false; }
    bool OwnKeyboardEnabled() { return false; }
    float CursorScale() { return Settings{}.cursorScale; }
    bool CursorDot() { return Settings{}.cursorDot; }
    Mode DefaultPanelMode() { return Mode::LazyFollow; }
    bool PanelSizeForFullscreen(int&, int&) { return false; }

    void Init(ID3D11Device*, ID3D11DeviceContext*) {}
    void SubmitFrame(const PresentedFrame&, bool, ViewId) {}
    void ReleaseView(ViewId, bool) {}
    void Shutdown() {}
    State GetState() { return State::Dormant; }
    bool IsVRRuntime() { return false; }

    void SetButtonListener(ButtonEdgeFn, void*) {}
    void BindHotkeyCallback(ViewId, std::uint32_t, std::uint32_t, std::uint8_t, HotkeyFn, void*) {}
    void BindHotkey(ViewId, std::uint32_t, std::uint32_t, std::uint8_t, std::uint32_t) {}
    void UnbindView(ViewId) {}
    void BindHostChord(std::uint32_t, std::uint32_t, std::uint8_t, HotkeyFn) {}
    bool ViewBindsButton(ViewId, std::uint32_t) { return false; }

    HeldButtons HeldButtonsNow() { return {}; }
    HeldButtons HeldButtonsPressedSince(std::uint64_t) { return {}; }

    void NoteTextFocus(ViewId, bool, TextField) {}
    void SetPlacement(ViewId, const Placement&) {}
    void ClearPlacement(ViewId) {}
    bool GetPlacement(ViewId, Placement&) { return false; }
    void Recenter(ViewId) {}
    void BeginViewDrag(ViewId) {}
    void EndViewDrag() {}

    void NoteButton(int, std::uint32_t, float) {}
    void NoteThumbstick(int, float, float) {}
}
