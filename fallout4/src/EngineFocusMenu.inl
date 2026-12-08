// Fallout 4's side of the host: no engine menu is opened for UI mode. Input is held at the game's input receivers
// (EngineKeyboard.inl). Included by src/Magelight.cpp, inside namespace Magelight.

    static bool EngineRegisterFocusMenu() { return false; }
