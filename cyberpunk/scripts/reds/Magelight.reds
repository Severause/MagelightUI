// Magelight's natives (MagelightCP.dll). A view is named by its mod id (its folder under r6/magelight) and its name
// in the manifest. Every call returns at once; what it changes shows within a frame.

public native func Magelight_IsReady() -> Bool;                                    // drawing works: views made, host not given up
public native func Magelight_HasView(mod: String, view: String) -> Bool;
public native func Magelight_Show(mod: String, view: String, show: Bool) -> Bool;  // hiding the UI-mode view closes it
public native func Magelight_IsVisible(mod: String, view: String) -> Bool;
// To the page: window[channel](text) if the page defined it, else magelight.on(channel), held until one subscribes.
public native func Magelight_Send(mod: String, view: String, channel: String, text: String) -> Bool;
public native func Magelight_OpenUIMode(mod: String, view: String) -> Bool;        // false for a HUD view
public native func Magelight_CloseUIMode() -> Void;
public native func Magelight_UIModeView() -> String;                               // "mod/view", "" = none
public native func Magelight_Reload(mod: String, view: String) -> Bool;
// Every view with "curve": true drawn bent like the game's HUD (true) or flat; settings.json's "curve" at start.
public native func Magelight_SetCurve(on: Bool) -> Void;
public native func Magelight_CurveOn() -> Bool;
// The mod list: the host's page of cards for the views whose manifest says "launcher". HasModList: the host has
// one this session and its page was made. OpenModList opens it, for a mod that binds its own key or button to it:
// false with no list, during a load and while another view holds UI mode; true when the list is already open
// (Magelight_UIModeView() is then "Magelight/launcher", and Magelight_CloseUIMode closes it).
public native func Magelight_HasModList() -> Bool;
public native func Magelight_OpenModList() -> Bool;
// The CET door's queue (scripts/cet/magelight); redscript listens through MagelightEvents.reds instead.
public native func Magelight_NextMessage() -> String;
