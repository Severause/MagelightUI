// Fallout 4's side of the host: the engine's end-of-frame call is not hooked. Included by src/Magelight.cpp, inside
// namespace Magelight.

    static bool InstallEngineEndHook() { return false; }
