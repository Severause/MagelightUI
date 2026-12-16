// inputprobe - what a page sees from the input Magelight hands Ultralight 2.0, offline on a CPU view. The host's own
// functions (src/InputCore.h) build the events. Sections:
//   paths    keys through Input::MakeKeyEvent as the flat window and the VR paths queue them (checked)
//   polled   the polled-keys filter around the constructor: who reads which key state, and what it hides (checked)
//   release  the modifier and button releases the host sends when focus goes (checked)
//   leave    a move outside the view as the leave the host sends a view the pointer left (checked)
//   guard    the page core's pointer guard, Input::kPointerGuardScript (checked)
//   contextmenu  the guard and the host's re-arm, as the host runs them: a right-click on selected text in a field (the
//            main frame, every kind of iframe), the Menu key, Shift+F10 and a page's own dispatch, with no fault and
//            no cancellation the page did not make itself (checked; runs last, since a fault ends the run)
//   routes   which view each pointer source's events go to, Input::PointerRoutes, with two VR hands (checked)
//   queue    the input queue a page frame drains, Input::QueueRule: moves merged, releases and markers kept (checked)
//   hittest  content hit testing's page function, HitTest::kPageScript, asked as the host asks it: what counts as an
//            element in Ultralight's WebKit (pointer-events, <html> and <body>, an iframe), and a page that replaces
//            elementFromPoint or __mlHit (checked)
//   lostkeys what the muted keyboard poll passes on, Input::LostKeys: only keys the window never got (checked)
//   keymessages  turning the window's key messages on and back under an exclusive keyboard, Input::KeyMessages (checked)
//   keys, dead, state, mouse, wheel   the matrix the design was made from (printed, a few checks): the events
//            Magelight 1.x built by hand, the bare 2.0 constructor and MakeKeyEvent side by side; the es-419 layout's
//            AltGr, ñ and dead key, and the dead key a layout holds; when the constructor reads the keyboard state;
//            what Ultralight does with mouse buttons, click counts, a lost release, the wheel's x/y
//   polledcontrol  the polled section run from a folder the filter does not exempt (build.bat runs it): the reads
//            it hides there, which shows the exemption is what keeps the page's modifiers
//   menufault, armfault  the standing controls (build.bat runs each alone; a fault passes and ends the run): the main
//            textarea without the guard, and an unclosed frame with the guard but no re-arm. WebKit still faulting
//            there shows the contextmenu section tests real faults
// Usage: inputprobe <sdkDir> [section ...] (default: every section but polledcontrol, menufault and armfault). Exit
// code = failed checks.
#include <windows.h>
#include <intrin.h>
#include <AppCore/Platform.h>
#include <Ultralight/Ultralight.h>

#include "InputCore.h"
#include "HitTestCore.h"

#ifndef MG_NO_MINHOOK
#include <MinHook.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>
#include <thread>
#include <vector>
#include "../fiber-gc-test/FiberRun.h"

using namespace ultralight;
namespace In = Magelight::Input;
namespace HT = Magelight::HitTest;

static const char* kPage = R"(<!doctype html><html><head><style>
body{margin:0;font:14px sans-serif}
#t{position:absolute;left:10px;top:10px;width:300px;height:24px}
#outer{position:absolute;left:10px;top:50px;width:300px;height:200px;overflow:auto;background:#eee}
#inner{margin-top:60px;width:250px;height:100px;overflow:auto;background:#ccc}
#other{position:absolute;left:350px;top:50px;width:300px;height:200px;overflow:auto;background:#ddd}
#btn{position:absolute;left:10px;top:300px;width:200px;height:60px;background:#bbf}
#btn:hover{background:#88f}
#sel{position:absolute;left:350px;top:300px;width:300px;height:80px}
#pb{position:absolute;left:10px;top:400px;width:100px;height:30px}
#la{position:absolute;left:150px;top:400px;width:100px;height:30px;display:block}
#ak{position:absolute;left:300px;top:400px;width:100px;height:30px}
#tall{position:absolute;left:0;top:0;width:1px;height:3000px}
</style></head><body>
<div id="tall"></div>
<input id="t">
<div id="outer"><div id="inner"><div id="innerc" style="height:800px">inner</div></div><div id="outerc" style="height:800px">outer filler</div></div>
<div id="other"><input id="t2"><div id="otherc" style="height:800px">other</div></div>
<div id="btn">button area</div>
<div id="sel">selectable text to select by dragging across it and more words here</div>
<button id="pb">press</button><a id="la" href="#went">link</a><button id="ak" accesskey="x">access</button>
<script>
window.L=[];window.__pb=0;window.__ak=0;
document.getElementById('pb').onclick=function(){window.__pb++;};
document.getElementById('ak').onclick=function(){window.__ak++;};
function tg(e){return e.target&&(e.target.id||e.target.tagName);}
['keydown','keypress','keyup'].forEach(function(n){document.addEventListener(n,function(e){L.push({t:n,key:e.key,code:e.code,kc:e.keyCode,cc:e.charCode,
  loc:e.location,rep:e.repeat,s:e.shiftKey,c:e.ctrlKey,a:e.altKey,m:e.metaKey,ag:e.getModifierState?e.getModifierState('AltGraph'):false});},true);});
document.addEventListener('input',function(e){L.push({t:'input',data:e.data});},true);
['mousedown','mouseup','click','auxclick','dblclick','contextmenu','mousemove','mouseover','mouseout','mouseleave'].forEach(function(n){document.addEventListener(n,function(e){
  L.push({t:n,b:e.button,bs:e.buttons,d:e.detail,x:e.clientX,y:e.clientY,s:e.shiftKey,c:e.ctrlKey,a:e.altKey,tr:e.isTrusted,tg:tg(e)});},true);});
document.addEventListener('wheel',function(e){L.push({t:'wheel',dy:e.deltaY,wd:e.wheelDeltaY,x:e.clientX,y:e.clientY,tg:tg(e)});},true);
document.addEventListener('focus',function(e){L.push({t:'focus',tg:tg(e)});},true);
function mods(o){return (o.s?'S':'')+(o.c?'C':'')+(o.a?'A':'')+(o.m?'M':'');}
function K(){return L.filter(function(o){return o.t.indexOf('key')==0||o.t=='input';}).map(function(o){
  if(o.t.indexOf('key')==0) return o.t.replace('key','')+'{'+JSON.stringify(o.key)+' '+(o.code||'""')+' kc'+o.kc+(o.t=='keypress'?' cc'+o.cc:'')+' L'+o.loc+(o.rep?' R':'')+
     (mods(o)?' '+mods(o):'')+(o.ag?' AG':'')+'}';
  return 'input('+JSON.stringify(o.data)+')';}).join(' ')+'  || value='+JSON.stringify(document.activeElement?document.activeElement.value:null);}
function KEV(t,code){for(var i=0;i<L.length;i++){var o=L[i];if(o.t==t&&o.code==code)return JSON.stringify(o.key)+'|'+o.code+'|L'+o.loc+'|'+mods(o)+(o.rep?'|R':'');}return 'none';}
function KP(){for(var i=0;i<L.length;i++){var o=L[i];if(o.t=='keypress')return JSON.stringify(o.key)+'|'+(o.code||'-')+'|'+mods(o);}return 'none';}
function VAL(){return JSON.stringify(document.activeElement?document.activeElement.value:null);}
function M(){return L.filter(function(o){return o.t!='focus'&&o.t!='mouseover'&&o.t!='mouseout'&&o.t!='mouseleave';}).map(function(o){
  if(o.t=='wheel') return 'wheel{tg='+o.tg+' dy='+o.dy+' at '+o.x+','+o.y+'}';
  return o.t+(o.tr===false?'*':'')+'{b'+o.b+' bs'+o.bs+' d'+o.d+' '+o.x+','+o.y+' '+o.tg+((o.s||o.c||o.a)?' '+(o.s?'S':'')+(o.c?'C':'')+(o.a?'A':''):'')+'}';}).join(' ');}
function CNT(t){return L.filter(function(o){return o.t==t;}).length;}
function ST(){return 'outer='+document.getElementById('outer').scrollTop+' inner='+document.getElementById('inner').scrollTop+
  ' other='+document.getElementById('other').scrollTop+' doc='+document.scrollingElement.scrollTop;}
</script></body></html>)";

static int g_fails = 0;
static void Expect(const std::string& name, const std::string& got, const std::string& want)
{
    const bool ok = got == want;
    if (!ok) ++g_fails;
    std::printf("%s  %-58s %s%s%s\n", ok ? "ok  " : "FAIL", name.c_str(), got.c_str(), ok ? "" : "   want ", ok ? "" : want.c_str());
}

// The main frame's DOM ready. `inject` runs at the main frame's window-object-ready, before any page script, where the
// host's InstallBridgeShims runs the page core.
struct Settle : LoadListener {
    bool done = false;
    const char* inject = nullptr;
    void OnWindowObjectReady(View* v, uint64_t, bool main, const String&) override
    {
        if (main && inject) { String ex; v->EvaluateScript(String(inject), &ex); }
    }
    void OnDOMReady(View*, uint64_t, bool main, const String&) override { if (main) done = true; }
};

static RefPtr<Renderer> g_r;
static RefPtr<View> g_v;
static void Pump(int n = 3) { for (int i = 0; i < n; ++i) { g_r->Update(); g_r->RefreshDisplay(0); g_r->Render(); FiberRun::BetweenFrames(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } }
static std::string Js(const std::string& s) { String ex; String out = g_v->EvaluateScript(String(s.c_str()), &ex); return std::string(out.utf8().data()); }
static void Wait(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

static RefPtr<View> NewView(const char* page = kPage, const char* url = "file:///page.html", const char* inject = nullptr)
{
    ViewConfig vc;
    vc.is_accelerated = false;
    RefPtr<View> v = g_r->CreateView(700, 500, vc, nullptr);
    static Settle ld;
    ld.done = false;
    ld.inject = inject;
    v->set_load_listener(&ld);
    v->LoadHTML(page, url);
    g_v = v;
    for (int i = 0; i < 400 && !ld.done; ++i) Pump(1);
    Pump(20);
    v->Focus();
    Pump();
    return v;
}

// ── Messages ─────────────────────────────────────────────────────────────
struct Msg { UINT msg; WPARAM w; LPARAM l; };
static LPARAM KL(UINT scan, bool ext, bool up, bool repeat = false, bool ctx = false)
{
    LPARAM l = 1 | (static_cast<LPARAM>(scan) << 16) | (ext ? (1 << 24) : 0) | (ctx ? (1 << 29) : 0);
    if (up) l |= (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31);
    else if (repeat) l |= (static_cast<LPARAM>(1) << 30);
    return l;
}
static Msg KD(UINT vk, UINT scan, bool ext = false, bool rep = false) { return { WM_KEYDOWN, vk, KL(scan, ext, false, rep) }; }
static Msg KU(UINT vk, UINT scan, bool ext = false) { return { WM_KEYUP, vk, KL(scan, ext, true) }; }
static Msg SKD(UINT vk, UINT scan, bool ext = false) { return { WM_SYSKEYDOWN, vk, KL(scan, ext, false, false, true) }; }
static Msg SKU(UINT vk, UINT scan, bool ext = false) { return { WM_SYSKEYUP, vk, KL(scan, ext, true, false, false) }; }
static Msg CH(wchar_t c, UINT scan = 0) { return { WM_CHAR, static_cast<WPARAM>(c), scan ? KL(scan, false, false) : 0 }; }

static bool IsKeyMsg(UINT m) { return m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP; }
static KeyEvent::Type TypeOf(UINT msg)
{
    return (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) ? KeyEvent::kType_RawKeyDown
         : (msg == WM_KEYUP || msg == WM_SYSKEYUP) ? KeyEvent::kType_KeyUp : KeyEvent::kType_Char;
}

// The modifier state a window message sequence implies, as GetKeyState reads it while the window proc handles each
// message (the host's CaptureKeyBits(true)).
struct ModTrack {
    std::uint16_t bits = In::kKbNumLock;
    void Apply(const Msg& m)
    {
        const bool down = (m.msg == WM_KEYDOWN || m.msg == WM_SYSKEYDOWN);
        if (!IsKeyMsg(m.msg)) return;
        const UINT scan = (m.l >> 16) & 0xFF; const bool ext = (m.l >> 24) & 1;
        std::uint16_t b = 0;
        if (m.w == VK_SHIFT) b = scan == 0x36 ? In::kKbRShift : In::kKbLShift;
        if (m.w == VK_CONTROL) b = ext ? In::kKbRCtrl : In::kKbLCtrl;
        if (m.w == VK_MENU) b = ext ? In::kKbRAlt : In::kKbLAlt;
        if (m.w == VK_LWIN) b = In::kKbLWin;
        if (m.w == VK_RWIN) b = In::kKbRWin;
        bits = static_cast<std::uint16_t>(down ? (bits | b) : (bits & ~b));
    }
    unsigned Mods() const { return In::ModsFromKeyBits(bits); }
    // The thread's own state: in sync with the sequence (as a window thread) or all up (the VR window thread).
    void ToThread(bool sync) const
    {
        BYTE ks[256]{};
        if (sync) In::ApplyKeyBits(ks, bits);
        ks[VK_NUMLOCK] = 1;
        SetKeyboardState(ks);
    }
};

static void ThreadAllUp() { BYTE ks[256]{}; ks[VK_NUMLOCK] = 1; SetKeyboardState(ks); }

// What the host fires for one queued message (DrainInputQueue's key cases): every key event through MakeKeyEvent,
// with the bits captured when it was queued; the window's control characters dropped. Each one also checks that
// MakeKeyEvent left the thread's whole keyboard state as it found it.
struct HostMsg { UINT msg; WPARAM w; LPARAM l; std::uint16_t keys; };
static int g_made = 0, g_notApplied = 0, g_notRestored = 0;
static KeyEvent HostKeyEvent(const HostMsg& e)
{
    const bool sys = e.msg == WM_SYSKEYDOWN || e.msg == WM_SYSKEYUP;
    bool applied = false;
    BYTE before[256]{}, after[256]{};
    GetKeyboardState(before);
    KeyEvent evt = In::MakeKeyEvent(TypeOf(e.msg), e.w, e.l, sys, e.keys, &applied);
    GetKeyboardState(after);
    ++g_made;
    if (!applied) { ++g_notApplied; std::printf("      !! the thread's keyboard state could not be read\n"); }
    if (std::memcmp(before, after, sizeof before) != 0) { ++g_notRestored; std::printf("      !! the thread's state was not put back\n"); }
    return evt;
}
static void FireHost(const HostMsg& e)
{
    if (e.msg == WM_CHAR) {
        const Char16 wch = static_cast<Char16>(e.w);
        if (wch < 0x20 && wch != L'\t' && wch != L'\r' && wch != L'\n') return;
    }
    g_v->FireKeyEvent(HostKeyEvent(e));
    Pump(1);
}

static std::string Hex(const String& s)
{
    std::string u = s.utf8().data(), out;
    for (unsigned char c : u) { char b[4]; std::snprintf(b, sizeof b, "%02X", c); out += b; }
    return out.empty() ? "-" : out;
}

static std::string Fields(const KeyEvent& e)
{
    char b[512];
    std::snprintf(b, sizeof b, "type=%d mods=%u vk=0x%02X native=0x%X kid='%s' text=%s utext=%s keypad=%d rep=%d sys=%d pe=%d",
                  static_cast<int>(e.type), e.modifiers, e.virtual_key_code, e.native_key_code, e.key_identifier.utf8().data(),
                  Hex(e.text).c_str(), Hex(e.unmodified_text).c_str(), e.is_keypad, e.is_auto_repeat, e.is_system_key,
                  e.platform_event != nullptr);
    return b;
}

// ── keys: the matrix ─────────────────────────────────────────────────────
enum class Build { Old, New, NewFix, Scoped };

// The hand-filled events Magelight 1.x built (Magelight.cpp's DrainInputQueue before 1.5.0, in substance), except
// that it also takes WM_SYSKEY* (1.x dropped those at the window proc).
static bool OldEvt(const Msg& e, unsigned mods, KeyEvent& evt)
{
    switch (e.msg) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        evt.type = KeyEvent::kType_RawKeyDown;
        evt.virtual_key_code = static_cast<int>(e.w);
        evt.native_key_code = static_cast<int>((e.l >> 16) & 0x1FF);
        GetKeyIdentifierFromVirtualKeyCode(evt.virtual_key_code, evt.key_identifier);
        evt.modifiers = mods;
        evt.is_system_key = (e.msg == WM_SYSKEYDOWN);
        evt.is_auto_repeat = (e.l & (1 << 30)) != 0;
        evt.is_keypad = false;
        return true;
    case WM_KEYUP: case WM_SYSKEYUP:
        evt.type = KeyEvent::kType_KeyUp;
        evt.virtual_key_code = static_cast<int>(e.w);
        evt.native_key_code = static_cast<int>((e.l >> 16) & 0x1FF);
        GetKeyIdentifierFromVirtualKeyCode(evt.virtual_key_code, evt.key_identifier);
        evt.modifiers = mods;
        evt.is_system_key = (e.msg == WM_SYSKEYUP);
        evt.is_keypad = false;
        return true;
    case WM_CHAR: {
        const Char16 wch = static_cast<Char16>(e.w);
        if (wch < 0x20 && wch != L'\t' && wch != L'\r' && wch != L'\n') return false;
        evt.type = KeyEvent::kType_Char;
        evt.modifiers = mods;
        evt.text = String(String16(&wch, 1));
        evt.unmodified_text = evt.text;
        return true;
    }
    }
    return false;
}

static void RunSeq(const char* name, const std::vector<Msg>& seq, Build b, bool sync, bool showFields, const char* field = "t")
{
    Js(std::string("document.getElementById('") + field + "').value='';document.getElementById('" + field + "').focus();L.length=0;");
    Pump();
    ModTrack mt;
    for (const Msg& e : seq) {
        mt.Apply(e);
        mt.ToThread(sync);
        if (e.msg == WM_CHAR) {
            const Char16 wch = static_cast<Char16>(e.w);
            if (wch < 0x20 && wch != L'\t' && wch != L'\r' && wch != L'\n') continue;   // Magelight's filter, both builds
        }
        if (b == Build::Old) {
            KeyEvent evt;
            if (!OldEvt(e, mt.Mods(), evt)) continue;
            g_v->FireKeyEvent(evt);
            Pump(1);
        } else if (b == Build::Scoped) {
            mt.ToThread(false);   // the thread knows nothing (VR); the bits carry the state
            FireHost({ e.msg, e.w, e.l, mt.bits });
        } else {
            KeyEvent evt(TypeOf(e.msg), e.w, e.l, e.msg == WM_SYSKEYDOWN || e.msg == WM_SYSKEYUP);
            if (showFields) std::printf("      ctor %-12s %s\n", e.msg == WM_CHAR ? "WM_CHAR" : (e.msg == WM_KEYUP || e.msg == WM_SYSKEYUP) ? "up" : "down", Fields(evt).c_str());
            if (b == Build::NewFix) {
                evt.modifiers = mt.Mods();
                if (evt.type == KeyEvent::kType_KeyUp) evt.is_auto_repeat = false;
            }
            g_v->FireKeyEvent(evt);
            Pump(1);
        }
    }
    Pump();
    const char* bn = b == Build::Old ? "old    " : b == Build::New ? "new    " : b == Build::Scoped ? "scoped " : "newfix ";
    std::printf("  %-22s %s%s %s\n", name, bn, sync ? "sync  " : "nosync", Js("K()").c_str());
    ThreadAllUp();
}

struct Case { const char* name; std::vector<Msg> seq; };

static HKL FindLayout(WORD layoutLo, WORD langLo)
{
    HKL list[32]; const int n = GetKeyboardLayoutList(32, list);
    for (int i = 0; i < n; ++i) {
        const auto v = reinterpret_cast<uintptr_t>(list[i]);
        if (LOWORD(v) == langLo || HIWORD(v) == layoutLo) return list[i];
    }
    return nullptr;
}
static HKL UseUs()
{
    HKL us = FindLayout(0x0409, 0x0409);
    if (us) ActivateKeyboardLayout(us, 0);
    return us;
}

static void KeysTest()
{
    std::printf("== keys (US layout): 1.x's hand-filled events, the bare constructor, MakeKeyEvent (scoped)\n");
    UseUs();
    std::printf("  active layout %p\n", static_cast<void*>(GetKeyboardLayout(0)));
    std::vector<Case> cases = {
        { "a", { KD('A', 0x1E), CH('a', 0x1E), KU('A', 0x1E) } },
        { "Shift+a", { KD(VK_SHIFT, 0x2A), KD('A', 0x1E), CH('A', 0x1E), KU('A', 0x1E), KU(VK_SHIFT, 0x2A) } },
        { "1", { KD('1', 0x02), CH('1', 0x02), KU('1', 0x02) } },
        { "Numpad5(NumLock)", { KD(VK_NUMPAD5, 0x4C), CH('5', 0x4C), KU(VK_NUMPAD5, 0x4C) } },
        { "Numpad4(NumLockOff)", { KD(VK_LEFT, 0x4B), KU(VK_LEFT, 0x4B) } },
        { "ArrowLeft", { KD(VK_LEFT, 0x4B, true), KU(VK_LEFT, 0x4B, true) } },
        { "ArrowLeft(noext)", { KD(VK_LEFT, 0x4B, false), KU(VK_LEFT, 0x4B, false) } },
        { "Enter", { KD(VK_RETURN, 0x1C), CH('\r', 0x1C), KU(VK_RETURN, 0x1C) } },
        { "NumpadEnter", { KD(VK_RETURN, 0x1C, true), CH('\r', 0x1C), KU(VK_RETURN, 0x1C, true) } },
        { "F5", { KD(VK_F5, 0x3F), KU(VK_F5, 0x3F) } },
        { "F10(sys)", { SKD(VK_F10, 0x44), SKU(VK_F10, 0x44) } },
        { "ShiftLeft", { KD(VK_SHIFT, 0x2A), KU(VK_SHIFT, 0x2A) } },
        { "ShiftRight", { KD(VK_SHIFT, 0x36), KU(VK_SHIFT, 0x36) } },
        { "ControlRight", { KD(VK_CONTROL, 0x1D, true), KU(VK_CONTROL, 0x1D, true) } },
        { "AltLeft(sys)", { SKD(VK_MENU, 0x38), SKU(VK_MENU, 0x38) } },
        { "Alt+x(sys)", { SKD(VK_MENU, 0x38), SKD('X', 0x2D), SKU('X', 0x2D), SKU(VK_MENU, 0x38) } },
        { "Escape", { KD(VK_ESCAPE, 0x01), CH(0x1B, 0x01), KU(VK_ESCAPE, 0x01) } },
        { "Space", { KD(VK_SPACE, 0x39), CH(' ', 0x39), KU(VK_SPACE, 0x39) } },
        { "Delete", { KD(VK_DELETE, 0x53, true), KU(VK_DELETE, 0x53, true) } },
        { "Backquote", { KD(VK_OEM_3, 0x29), CH('`', 0x29), KU(VK_OEM_3, 0x29) } },
        { "a repeat", { KD('A', 0x1E), CH('a', 0x1E), KD('A', 0x1E, false, true), CH('a', 0x1E), KU('A', 0x1E) } },
        { "char-only(vk0 VR)", { KD(0, 0), CH('z'), { WM_KEYUP, 0, (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31) } } },
        { "bare WM_CHAR", { CH('q') } },
    };
    for (const Case& c : cases) {
        RunSeq(c.name, c.seq, Build::Old, true, false);
        RunSeq(c.name, c.seq, Build::New, true, true);
        RunSeq(c.name, c.seq, Build::New, false, false);
        RunSeq(c.name, c.seq, Build::NewFix, false, false);
        RunSeq(c.name, c.seq, Build::Scoped, false, false);
    }
    // MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) vs _EX for the keys Magelight makes up from a bare VK.
    const UINT vks[] = { VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_DELETE, VK_HOME, VK_BACK, VK_RETURN, VK_TAB, VK_ESCAPE, VK_SPACE,
                         VK_RCONTROL, VK_RMENU, VK_RSHIFT };
    for (UINT vk : vks)
        std::printf("  MapVirtualKeyW vk=0x%02X  VSC=0x%02X  VSC_EX=0x%04X  SyntheticKeyLParam=0x%08llX\n", vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC),
                    MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX), static_cast<unsigned long long>(In::SyntheticKeyLParam(vk, false)));
}

// ── dead: es-419 ─────────────────────────────────────────────────────────
static HKL FindEs() { return FindLayout(0x080A, 0x580A); }

static void DeadTest()
{
    std::printf("== non-US layout (es-419, 080A)\n");
    HKL es = FindEs();
    HKL prev = GetKeyboardLayout(0);
    if (!es) { std::printf("  es-419 layout not loaded in this session - skipped\n"); return; }
    ActivateKeyboardLayout(es, 0);
    std::printf("  active layout %p\n", static_cast<void*>(GetKeyboardLayout(0)));
    BYTE ks0[256]{}; ks0[VK_NUMLOCK] = 1;
    wchar_t buf[8];
    auto clear = [&]() { for (int i = 0; i < 3; ++i) if (ToUnicodeEx(VK_SPACE, 0x39, ks0, buf, 8, 0, es) >= 0) break; };
    std::vector<UINT> dead;
    for (UINT vk = 0x30; vk < 0xFF; ++vk) {
        const UINT sc = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, es);
        if (!sc) continue;
        const int n = ToUnicodeEx(vk, sc, ks0, buf, 8, 0, es);
        if (n < 0) { dead.push_back(vk); clear(); }
    }
    for (UINT vk : dead) std::printf("  dead key vk=0x%02X scan=0x%02X\n", vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, es));
    std::vector<Msg> altgr = { KD(VK_CONTROL, 0x1D), KD(VK_MENU, 0x38, true), KD('Q', 0x10), CH(L'@', 0x10), KU('Q', 0x10),
                               KU(VK_MENU, 0x38, true), KU(VK_CONTROL, 0x1D) };
    RunSeq("AltGr+Q", altgr, Build::Old, true, false);
    RunSeq("AltGr+Q", altgr, Build::New, true, true);
    RunSeq("AltGr+Q", altgr, Build::New, false, false);
    RunSeq("AltGr+Q", altgr, Build::Scoped, false, false);
    const UINT nyVk = VkKeyScanExW(L'ñ', es) & 0xFF;
    const UINT nySc = MapVirtualKeyExW(nyVk, MAPVK_VK_TO_VSC, es);
    std::printf("  ñ is vk=0x%02X scan=0x%02X\n", nyVk, nySc);
    std::vector<Msg> ny = { KD(nyVk, nySc), CH(L'ñ', nySc), KU(nyVk, nySc) };
    RunSeq("ñ", ny, Build::Old, true, false);
    RunSeq("ñ", ny, Build::Scoped, false, false);
    if (!dead.empty()) {
        const UINT dv = dead[0], ds = MapVirtualKeyExW(dv, MAPVK_VK_TO_VSC, es);
        int n = ToUnicodeEx(dv, ds, ks0, buf, 8, 0, es); const int n2 = ToUnicodeEx('E', 0x12, ks0, buf, 8, 0, es);
        const wchar_t composed = n2 > 0 ? buf[0] : 0;
        clear();
        std::printf("  dead 0x%02X then e: %d, %d -> U+%04X\n", dv, n, n2, static_cast<unsigned>(composed));
        std::vector<Msg> de = { KD(dv, ds), KU(dv, ds), KD('E', 0x12), CH(composed ? composed : L'e', 0x12), KU('E', 0x12) };
        RunSeq("dead+e", de, Build::Old, true, false);
        RunSeq("dead+e", de, Build::Scoped, false, false);
        // Does making a key event disturb the dead key the thread holds? (TranslateMessage and the VR path's
        // ToUnicode keep it there.)
        auto trial = [&](const char* what, auto between) {
            clear();
            const int a = ToUnicodeEx(dv, ds, ks0, buf, 8, 0, es);
            between();
            const int c = ToUnicodeEx('E', 0x12, ks0, buf, 8, 0, es);
            Expect(std::string("dead key kept across ") + what, (a == -1 && c == 1 && buf[0] == composed) ? "composed" : "lost", "composed");
            clear();
        };
        trial("nothing", []() {});
        trial("MakeKeyEvent(dead) + Fire", [&]() {
            const KeyEvent e = In::MakeKeyEvent(KeyEvent::kType_RawKeyDown, dv, KL(ds, false, false), false, In::kKbNumLock | In::kKbLShift);
            g_v->FireKeyEvent(e); });
        trial("MakeKeyEvent('E') + Fire", [&]() {
            const KeyEvent e = In::MakeKeyEvent(KeyEvent::kType_RawKeyDown, 'E', KL(0x12, false, false), false, In::kKbNumLock);
            g_v->FireKeyEvent(e); });
        trial("MakeKeyEvent(Char) + Fire", [&]() {
            const KeyEvent e = In::MakeKeyEvent(KeyEvent::kType_Char, L'e', KL(0x12, false, false), false, In::kKbNumLock);
            g_v->FireKeyEvent(e); });
        trial("Pump", [&]() { Pump(2); });
    }
    ActivateKeyboardLayout(prev, 0);
}

// ── state: when the constructor reads the keyboard state ─────────────────
static void StateTest()
{
    std::printf("== keyboard state: constructor time or fire time\n");
    UseUs();
    BYTE up[256]{}; up[VK_NUMLOCK] = 1;
    BYTE sh[256]{}; sh[VK_NUMLOCK] = 1; sh[VK_SHIFT] = sh[VK_LSHIFT] = 0x80;
    auto fire = [](const char* what, BYTE* atCtor, BYTE* atFire, unsigned pubMods) {
        Js("document.getElementById('t').value='';document.getElementById('t').focus();L.length=0;"); Pump();
        SetKeyboardState(atCtor);
        KeyEvent e(KeyEvent::kType_RawKeyDown, 'A', KL(0x1E, false, false), false);
        e.modifiers = pubMods;
        SetKeyboardState(atFire);
        g_v->FireKeyEvent(e);
        Pump();
        ThreadAllUp();
        std::printf("  %-44s %s\n", what, Js("K()").c_str());
    };
    fire("shift at ctor, up at fire:", sh, up, 0);
    fire("up at ctor, shift at fire:", up, sh, 0);
    fire("up at both, public modifiers=Shift:", up, up, KeyEvent::kMod_ShiftKey);
    // A constructor keydown then a hand-built Char (the host builds a surrogate pair's Char by hand).
    Js("document.getElementById('t').value='';document.getElementById('t').focus();L.length=0;"); Pump();
    FireHost({ WM_KEYDOWN, 0, 0, In::kKbNumLock });
    const Char16 pair[2] = { 0xD83D, 0xDE00 };
    KeyEvent c; c.type = KeyEvent::kType_Char; c.text = String(String16(pair, 2)); c.unmodified_text = c.text; g_v->FireKeyEvent(c); Pump(1);
    FireHost({ WM_KEYUP, 0, (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31), In::kKbNumLock });
    Pump();
    Expect("emoji: MakeKeyEvent down(vk0) + hand Char pair", Js("VAL()"), "\"\xF0\x9F\x98\x80\"");
    // Keys made up with lparam 0 still edit, but read code "Unidentified" or the keypad.
    auto edit = [&](const char* what, UINT vk, LPARAM l) {
        Js("var t=document.getElementById('t');t.value='abcd';t.focus();t.setSelectionRange(2,2);L.length=0;"); Pump();
        FireHost({ WM_KEYDOWN, vk, l, In::kKbNumLock });
        FireHost({ WM_KEYUP, vk, l | (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31), In::kKbNumLock });
        Pump();
        std::printf("  %-40s value=%s caret=%s  %s\n", what, Js("VAL()").c_str(),
                    Js("String(document.getElementById('t').selectionStart)").c_str(), Js("K()").c_str());
    };
    edit("Backspace, lparam 0:", VK_BACK, 0);
    edit("Delete, lparam 0:", VK_DELETE, 0);
    edit("ArrowLeft, lparam 0:", VK_LEFT, 0);
    edit("ArrowLeft, scan 0x4B no ext:", VK_LEFT, KL(0x4B, false, false));
    edit("ArrowLeft, SyntheticKeyLParam:", VK_LEFT, In::SyntheticKeyLParam(VK_LEFT, false));
    // A thread whose own state is busy (keys down, Caps Lock on, the other side's modifiers): MakeKeyEvent's bits win
    // for the event, and the thread gets its own state back (FireHost compares all 256 bytes).
    {
        Js("var t=document.getElementById('t');t.value='';t.focus();L.length=0;"); Pump();
        BYTE busy[256]{};
        busy[VK_CAPITAL] = 1; busy['Q'] = 0x80; busy[VK_RCONTROL] = busy[VK_CONTROL] = 0x80; busy[VK_NUMLOCK] = 0;
        SetKeyboardState(busy);
        FireHost({ WM_KEYDOWN, 'A', KL(0x1E, false, false), In::kKbNumLock | In::kKbLShift });
        FireHost({ WM_CHAR, 'A', KL(0x1E, false, false), In::kKbNumLock | In::kKbLShift });
        FireHost({ WM_KEYUP, 'A', KL(0x1E, false, true), In::kKbNumLock | In::kKbLShift });
        BYTE now[256]{};
        GetKeyboardState(now);
        Expect("busy thread state: the event has the bits", Js("KEV('keydown','KeyA')"), "\"A\"|KeyA|L0|S");
        Expect("busy thread state: kept", (now[VK_CAPITAL] & 1) && (now['Q'] & 0x80) && (now[VK_RCONTROL] & 0x80) ? "kept" : "changed", "kept");
        ThreadAllUp();
    }
    // A key-up's bit 30 reads as a repeat unless MakeKeyEvent drops it.
    Js("document.getElementById('t').focus();L.length=0;"); Pump();
    { KeyEvent e(KeyEvent::kType_KeyUp, 'A', KL(0x1E, false, true), false); g_v->FireKeyEvent(e); Pump(); }
    Expect("bare constructor key-up with bit 30", Js("KEV('keyup','KeyA')"), "\"a\"|KeyA|L0||R");
    Js("L.length=0;"); Pump();
    FireHost({ WM_KEYUP, 'A', KL(0x1E, false, true), In::kKbNumLock });
    Expect("MakeKeyEvent key-up with bit 30", Js("KEV('keyup','KeyA')"), "\"a\"|KeyA|L0|");
}

// ── paths: the host's messages, flat and VR ──────────────────────────────
enum class Phase { Down, Repeat, Up };
struct Dik { std::uint32_t scan; Phase phase; };

// The VR sink: Magelight.cpp's QueueScancodeAsText, through the same Input::FromScancode, with the keyboard's live
// modifier state (`bits`, tracked from the scancodes) and its ToUnicode for the text.
static void SimScancode(std::vector<HostMsg>& out, std::uint32_t scan, Phase phase, bool numLock, std::uint16_t bits)
{
    const In::ScancodeKey key = In::FromScancode(scan, numLock);
    if (!key.vk) return;
    if (phase == Phase::Up) {
        out.push_back({ WM_KEYUP, key.vk, key.lparam | 1 | (static_cast<LPARAM>(1) << 30) | (static_cast<LPARAM>(1) << 31), bits });
        return;
    }
    const LPARAM down = key.lparam | 1 | (phase == Phase::Repeat ? (static_cast<LPARAM>(1) << 30) : 0);
    out.push_back({ WM_KEYDOWN, key.vk, down, bits });
    BYTE ks[256]{};
    if (bits & (In::kKbLShift | In::kKbRShift)) ks[VK_SHIFT] = 0x80;
    if (bits & (In::kKbLCtrl | In::kKbRCtrl)) ks[VK_CONTROL] = 0x80;
    if (bits & (In::kKbLAlt | In::kKbRAlt)) ks[VK_MENU] = 0x80;
    if (bits & In::kKbCaps) ks[VK_CAPITAL] = 1;
    wchar_t buf[8]{};
    const int n = ToUnicode(key.vk, key.make, ks, buf, 7, 0);
    for (int i = 0; i < n && i < 7; ++i)
        if (buf[i] >= 0x20 || buf[i] == L'\t' || buf[i] == L'\r') out.push_back({ WM_CHAR, buf[i], down, bits });
}
static std::uint16_t DikBit(std::uint32_t scan)
{
    switch (scan) {
    case 0x2A: return In::kKbLShift; case 0x36: return In::kKbRShift;
    case 0x1D: return In::kKbLCtrl;  case 0x9D: return In::kKbRCtrl;
    case 0x38: return In::kKbLAlt;   case 0xB8: return In::kKbRAlt;
    case 0xDB: return In::kKbLWin;   case 0xDC: return In::kKbRWin;
    default: return 0;
    }
}

struct PathCase {
    const char* name;
    std::vector<Msg> flat;     // the window's messages (empty: no flat path for it)
    std::vector<Dik> vr;       // the engine keyboard's scancodes (empty: no VR sink path)
    const char* code;          // the key the checks look at
    const char* down;          // its keydown: "key"|code|Llocation|modifiers
    const char* press;         // the first keypress ("key"|code|modifiers), or nullptr
    const char* value;         // the field afterwards, or nullptr
    bool numLock = true;
    std::uint16_t vrExtra = 0; // keyboard state the scancodes do not show (AltGr's left Ctrl)
};

static void RunPath(const PathCase& c, bool vr)
{
    Js("var t=document.getElementById('t');t.value='hello';t.focus();t.setSelectionRange(5,5);L.length=0;"); Pump();
    std::vector<HostMsg> q;
    if (!vr) {
        ModTrack mt;
        if (!c.numLock) mt.bits = static_cast<std::uint16_t>(mt.bits & ~In::kKbNumLock);
        for (const Msg& m : c.flat) { mt.Apply(m); q.push_back({ m.msg, m.w, m.l, mt.bits }); }
    } else {
        std::uint16_t bits = static_cast<std::uint16_t>((c.numLock ? In::kKbNumLock : 0) | c.vrExtra);
        for (const Dik& d : c.vr) {
            const std::uint16_t b = DikBit(d.scan);
            bits = static_cast<std::uint16_t>(d.phase == Phase::Up ? (bits & ~b) : (bits | b));
            SimScancode(q, d.scan, d.phase, c.numLock, bits);
        }
    }
    ThreadAllUp();   // the window thread's own state is neither the queue's nor current: MakeKeyEvent carries it
    for (const HostMsg& e : q) FireHost(e);
    Pump();
    const std::string tag = std::string(vr ? "VR   " : "flat ") + c.name;
    Expect(tag + " keydown", Js(std::string("KEV('keydown','") + c.code + "')"), c.down);
    if (c.press) Expect(tag + " keypress", Js("KP()"), c.press);
    if (c.value) Expect(tag + " field", Js("VAL()"), c.value);
    Expect(tag + " keyup", Js(std::string("KEV('keyup','") + c.code + "').split('|').slice(0,3).join('|')"),
           std::string(c.down).substr(0, std::string(c.down).rfind('|')));
}

static void PathsTest()
{
    std::printf("== paths: the flat window's messages and the VR sink's scancodes, through MakeKeyEvent (thread state all up)\n");
    UseUs();
    const std::vector<PathCase> us = {
        { "a", { KD('A', 0x1E), CH('a', 0x1E), KU('A', 0x1E) }, { { 0x1E, Phase::Down }, { 0x1E, Phase::Up } },
          "KeyA", "\"a\"|KeyA|L0|", "\"a\"|KeyA|", "\"helloa\"" },
        { "Shift+a", { KD(VK_SHIFT, 0x2A), KD('A', 0x1E), CH('A', 0x1E), KU('A', 0x1E), KU(VK_SHIFT, 0x2A) },
          { { 0x2A, Phase::Down }, { 0x1E, Phase::Down }, { 0x1E, Phase::Up }, { 0x2A, Phase::Up } },
          "KeyA", "\"A\"|KeyA|L0|S", "\"A\"|KeyA|S", "\"helloA\"" },
        { "Digit1", { KD('1', 0x02), CH('1', 0x02), KU('1', 0x02) }, { { 0x02, Phase::Down }, { 0x02, Phase::Up } },
          "Digit1", "\"1\"|Digit1|L0|", "\"1\"|Digit1|", "\"hello1\"" },
        { "Numpad5 (NumLock on)", { KD(VK_NUMPAD5, 0x4C), CH('5', 0x4C), KU(VK_NUMPAD5, 0x4C) },
          { { 0x4C, Phase::Down }, { 0x4C, Phase::Up } }, "Numpad5", "\"5\"|Numpad5|L3|", "\"5\"|Numpad5|", "\"hello5\"" },
        { "Numpad4 (NumLock off)", { KD(VK_LEFT, 0x4B), KU(VK_LEFT, 0x4B) }, { { 0x4B, Phase::Down }, { 0x4B, Phase::Up } },
          "Numpad4", "\"ArrowLeft\"|Numpad4|L3|", nullptr, nullptr, false },
        { "NumpadDivide", { KD(VK_DIVIDE, 0x35, true), CH('/', 0x35), KU(VK_DIVIDE, 0x35, true) },
          { { 0xB5, Phase::Down }, { 0xB5, Phase::Up } }, "NumpadDivide", "\"/\"|NumpadDivide|L3|", nullptr, "\"hello/\"" },
        { "NumpadEnter", { KD(VK_RETURN, 0x1C, true), CH('\r', 0x1C), KU(VK_RETURN, 0x1C, true) },
          { { 0x9C, Phase::Down }, { 0x9C, Phase::Up } }, "NumpadEnter", "\"Enter\"|NumpadEnter|L3|", nullptr, nullptr },
        { "ArrowLeft", { KD(VK_LEFT, 0x4B, true), KU(VK_LEFT, 0x4B, true) }, { { 0xCB, Phase::Down }, { 0xCB, Phase::Up } },
          "ArrowLeft", "\"ArrowLeft\"|ArrowLeft|L0|", nullptr, nullptr },
        { "ArrowRight", { KD(VK_RIGHT, 0x4D, true), KU(VK_RIGHT, 0x4D, true) }, { { 0xCD, Phase::Down }, { 0xCD, Phase::Up } },
          "ArrowRight", "\"ArrowRight\"|ArrowRight|L0|", nullptr, nullptr },
        { "ArrowUp", { KD(VK_UP, 0x48, true), KU(VK_UP, 0x48, true) }, { { 0xC8, Phase::Down }, { 0xC8, Phase::Up } },
          "ArrowUp", "\"ArrowUp\"|ArrowUp|L0|", nullptr, nullptr },
        { "ArrowDown", { KD(VK_DOWN, 0x50, true), KU(VK_DOWN, 0x50, true) }, { { 0xD0, Phase::Down }, { 0xD0, Phase::Up } },
          "ArrowDown", "\"ArrowDown\"|ArrowDown|L0|", nullptr, nullptr },
        { "Home", { KD(VK_HOME, 0x47, true), KU(VK_HOME, 0x47, true) }, { { 0xC7, Phase::Down }, { 0xC7, Phase::Up } },
          "Home", "\"Home\"|Home|L0|", nullptr, nullptr },
        { "Delete", { KD(VK_DELETE, 0x53, true), KU(VK_DELETE, 0x53, true) }, { { 0xD3, Phase::Down }, { 0xD3, Phase::Up } },
          "Delete", "\"Delete\"|Delete|L0|", nullptr, nullptr },
        { "Backspace", { KD(VK_BACK, 0x0E), CH(0x08, 0x0E), KU(VK_BACK, 0x0E) }, { { 0x0E, Phase::Down }, { 0x0E, Phase::Up } },
          "Backspace", "\"Backspace\"|Backspace|L0|", nullptr, "\"hell\"" },
        { "ShiftRight", { KD(VK_SHIFT, 0x36), KU(VK_SHIFT, 0x36) }, { { 0x36, Phase::Down }, { 0x36, Phase::Up } },
          "ShiftRight", "\"Shift\"|ShiftRight|L2|S", nullptr, nullptr },
        { "ControlRight", { KD(VK_CONTROL, 0x1D, true), KU(VK_CONTROL, 0x1D, true) }, { { 0x9D, Phase::Down }, { 0x9D, Phase::Up } },
          "ControlRight", "\"Control\"|ControlRight|L2|C", nullptr, nullptr },
        { "AltRight", { SKD(VK_MENU, 0x38, true), SKU(VK_MENU, 0x38, true) }, { { 0xB8, Phase::Down }, { 0xB8, Phase::Up } },
          "AltRight", "\"Alt\"|AltRight|L2|A", nullptr, nullptr },
        { "AltLeft", { SKD(VK_MENU, 0x38), SKU(VK_MENU, 0x38) }, { { 0x38, Phase::Down }, { 0x38, Phase::Up } },
          "AltLeft", "\"Alt\"|AltLeft|L1|A", nullptr, nullptr },
        // The constructor reads no Windows-key state (GetKeyState of Shift, Ctrl, Alt and Caps Lock only, the polled
        // section shows), so metaKey is false whatever the bits say.
        { "MetaLeft", { KD(VK_LWIN, 0x5B, true), KU(VK_LWIN, 0x5B, true) }, { { 0xDB, Phase::Down }, { 0xDB, Phase::Up } },
          "MetaLeft", "\"Meta\"|MetaLeft|L1|", nullptr, nullptr },
        { "F10", { SKD(VK_F10, 0x44), SKU(VK_F10, 0x44) }, { { 0x44, Phase::Down }, { 0x44, Phase::Up } },
          "F10", "\"F10\"|F10|L0|", nullptr, nullptr },
        { "Ctrl+A (select all) then x", { KD(VK_CONTROL, 0x1D), KD('A', 0x1E), CH(0x01, 0x1E), KU('A', 0x1E), KU(VK_CONTROL, 0x1D),
                                          KD('X', 0x2D), CH('x', 0x2D), KU('X', 0x2D) },
          { { 0x1D, Phase::Down }, { 0x1E, Phase::Down }, { 0x1E, Phase::Up }, { 0x1D, Phase::Up }, { 0x2D, Phase::Down }, { 0x2D, Phase::Up } },
          "KeyA", "\"a\"|KeyA|L0|C", "\"x\"|KeyX|", "\"x\"" },
        { "Ctrl+Shift+ArrowLeft (select a word)", { KD(VK_CONTROL, 0x1D), KD(VK_SHIFT, 0x2A), KD(VK_LEFT, 0x4B, true), KU(VK_LEFT, 0x4B, true),
                                                   KU(VK_SHIFT, 0x2A), KU(VK_CONTROL, 0x1D), KD('X', 0x2D), CH('x', 0x2D), KU('X', 0x2D) },
          { { 0x1D, Phase::Down }, { 0x2A, Phase::Down }, { 0xCB, Phase::Down }, { 0xCB, Phase::Up }, { 0x2A, Phase::Up }, { 0x1D, Phase::Up },
            { 0x2D, Phase::Down }, { 0x2D, Phase::Up } },
          "ArrowLeft", "\"ArrowLeft\"|ArrowLeft|L0|SC", "\"x\"|KeyX|", "\"x\"" },
        { "a held (repeat)", { KD('A', 0x1E), CH('a', 0x1E), KD('A', 0x1E, false, true), CH('a', 0x1E), KU('A', 0x1E) },
          { { 0x1E, Phase::Down }, { 0x1E, Phase::Repeat }, { 0x1E, Phase::Up } }, "KeyA", "\"a\"|KeyA|L0|", "\"a\"|KeyA|", "\"helloaa\"" },
    };
    for (const PathCase& c : us) {
        if (!c.flat.empty()) RunPath(c, false);
        if (!c.vr.empty()) RunPath(c, true);
    }
    // The keys the host makes up from a bare virtual key (SyntheticKeyLParam): the VR laser keyboard (OnOwnKeyboardKey),
    // Magelight_DeliverVKey, OpenComposite's control keys, the sink's Escape, the runtime keyboard's Backspace.
    struct Made { UINT vk; const char* code; const char* down; const char* value; };
    const Made made[] = {
        { VK_LEFT, "ArrowLeft", "\"ArrowLeft\"|ArrowLeft|L0|", nullptr }, { VK_RIGHT, "ArrowRight", "\"ArrowRight\"|ArrowRight|L0|", nullptr },
        { VK_UP, "ArrowUp", "\"ArrowUp\"|ArrowUp|L0|", nullptr }, { VK_DOWN, "ArrowDown", "\"ArrowDown\"|ArrowDown|L0|", nullptr },
        { VK_HOME, "Home", "\"Home\"|Home|L0|", nullptr }, { VK_END, "End", "\"End\"|End|L0|", nullptr },
        { VK_DELETE, "Delete", "\"Delete\"|Delete|L0|", nullptr }, { VK_BACK, "Backspace", "\"Backspace\"|Backspace|L0|", "\"hell\"" },
        { VK_RETURN, "Enter", "\"Enter\"|Enter|L0|", nullptr }, { VK_TAB, "Tab", "\"Tab\"|Tab|L0|", nullptr },
        { VK_ESCAPE, "Escape", "\"Escape\"|Escape|L0|", nullptr },
    };
    for (const Made& m : made) {
        Js("var t=document.getElementById('t');t.value='hello';t.focus();t.setSelectionRange(5,5);L.length=0;"); Pump();
        ThreadAllUp();
        FireHost({ WM_KEYDOWN, m.vk, In::SyntheticKeyLParam(m.vk, false), In::kKbNumLock });
        FireHost({ WM_KEYUP, m.vk, In::SyntheticKeyLParam(m.vk, true), In::kKbNumLock });
        Pump();
        const std::string tag = std::string("made-up ") + m.code;
        Expect(tag + " keydown", Js(std::string("KEV('keydown','") + m.code + "')"), m.down);
        Expect(tag + " keyup", Js(std::string("KEV('keyup','") + m.code + "')"), m.down);
        if (m.value) Expect(tag + " field", Js("VAL()"), m.value);
    }
    // A layout that moves keys (AZERTY's A sits where US has Q: VK 'A', scancode 0x10). `code` is the scancode's place
    // on a US keyboard and keyCode the layout's virtual key, so a page turning a keydown into a Windows VK (a hotkey
    // its plugin polls) must read keyCode; the docs promise both.
    {
        Js("var t=document.getElementById('t');t.value='';t.focus();L.length=0;"); Pump();
        ThreadAllUp();
        FireHost({ WM_KEYDOWN, 'A', KL(0x10, false, false), In::kKbNumLock });
        FireHost({ WM_KEYUP, 'A', KL(0x10, false, true), In::kKbNumLock });
        Pump();
        Expect("VK 'A' at the US Q place: keydown key|code|keyCode",
               Js("(function(){for(var i=0;i<L.length;i++){var o=L[i];if(o.t=='keydown')return JSON.stringify(o.key)+'|'+o.code+'|'+o.kc;}return 'none';})()"),
               "\"a\"|KeyQ|65");
    }

    HKL es = FindEs();
    if (!es) { std::printf("  es-419 layout not loaded in this session - its paths skipped\n"); return; }
    HKL prev = GetKeyboardLayout(0);
    ActivateKeyboardLayout(es, 0);
    // AltGr: Windows sends a left Ctrl with the right Alt, and the keyboard's state holds both (vrExtra); the engine
    // keyboard shows only the right Alt.
    const std::vector<PathCase> esCases = {
        { "es-419 AltGr+Q", { KD(VK_CONTROL, 0x1D), KD(VK_MENU, 0x38, true), KD('Q', 0x10), CH(L'@', 0x10), KU('Q', 0x10),
                              KU(VK_MENU, 0x38, true), KU(VK_CONTROL, 0x1D) },
          { { 0xB8, Phase::Down }, { 0x10, Phase::Down }, { 0x10, Phase::Up }, { 0xB8, Phase::Up } },
          "KeyQ", "\"@\"|KeyQ|L0|CA", "\"@\"|KeyQ|CA", "\"hello@\"", true, In::kKbLCtrl },
        { "es-419 AltGr key", { KD(VK_CONTROL, 0x1D), KD(VK_MENU, 0x38, true), KU(VK_MENU, 0x38, true), KU(VK_CONTROL, 0x1D) },
          { { 0xB8, Phase::Down }, { 0xB8, Phase::Up } },
          "AltRight", "\"AltGraph\"|AltRight|L2|CA", nullptr, nullptr, true, In::kKbLCtrl },
        { "es-419 ñ", { KD(0xC0, 0x27), CH(L'ñ', 0x27), KU(0xC0, 0x27) }, { { 0x27, Phase::Down }, { 0x27, Phase::Up } },
          "Semicolon", "\"ñ\"|Semicolon|L0|", "\"ñ\"|Semicolon|", "\"helloñ\"" },
        { "es-419 dead key then e", { KD(0xBA, 0x1A), KU(0xBA, 0x1A), KD('E', 0x12), CH(L'é', 0x12), KU('E', 0x12) },
          { { 0x1A, Phase::Down }, { 0x1A, Phase::Up }, { 0x12, Phase::Down }, { 0x12, Phase::Up } },
          "BracketLeft", "\"Dead\"|BracketLeft|L0|", "\"é\"|KeyE|", "\"helloé\"" },
        { "es-419 Shift+ñ", { KD(VK_SHIFT, 0x2A), KD(0xC0, 0x27), CH(L'Ñ', 0x27), KU(0xC0, 0x27), KU(VK_SHIFT, 0x2A) },
          { { 0x2A, Phase::Down }, { 0x27, Phase::Down }, { 0x27, Phase::Up }, { 0x2A, Phase::Up } },
          "Semicolon", "\"Ñ\"|Semicolon|L0|S", "\"Ñ\"|Semicolon|S", "\"helloÑ\"" },
    };
    for (const PathCase& c : esCases) {
        RunPath(c, false);
        RunPath(c, true);
    }
    ActivateKeyboardLayout(prev, 0);
}

// ── polled: the polled-keys filter around the constructor ────────────────
#ifndef MG_NO_MINHOOK
using KeyStateFn = SHORT(WINAPI*)(int);
using KbStateFn = BOOL(WINAPI*)(PBYTE);
static KeyStateFn g_nextKeyState = nullptr, g_nextAsync = nullptr;
static KbStateFn g_nextKbState = nullptr;
static const void* g_self = nullptr;
static bool g_record = false;
struct Read { const char* fn; int vk; const void* base; bool hidden; };
static std::vector<Read> g_reads;

static std::wstring ModulePath(const void* base)
{
    wchar_t buf[1024]{};
    const DWORD n = GetModuleFileNameW(reinterpret_cast<HMODULE>(const_cast<void*>(base)), buf, 1023);
    return std::wstring(buf, n);
}
// Magelight.cpp's HidePolledKey with UI mode on: never the mouse buttons or the filtering module itself; another
// mod's plugin by Input::IsForeignPluginPath.
static bool Hidden(int vk, void* ra)
{
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON || vk == VK_XBUTTON1 || vk == VK_XBUTTON2) return false;
    PVOID base = nullptr;
    if (!RtlPcToFileHeader(ra, &base) || !base || base == g_self) return false;
    std::wstring lower = ModulePath(base);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return !lower.empty() && In::IsForeignPluginPath(lower);
}
static void Note(const char* fn, int vk, void* ra, bool hidden)
{
    if (!g_record) return;
    PVOID base = nullptr;
    RtlPcToFileHeader(ra, &base);
    g_reads.push_back({ fn, vk, base, hidden });
}
static SHORT WINAPI HookKeyState(int vk)
{
    const SHORT st = g_nextKeyState(vk);
    const bool hide = (st & 0x8000) && Hidden(vk, _ReturnAddress());
    Note("GetKeyState", vk, _ReturnAddress(), hide);
    return hide ? static_cast<SHORT>(st & 1) : st;
}
static SHORT WINAPI HookAsync(int vk)
{
    const SHORT st = g_nextAsync(vk);
    const bool hide = st != 0 && Hidden(vk, _ReturnAddress());
    Note("GetAsyncKeyState", vk, _ReturnAddress(), hide);
    return hide ? 0 : st;
}
static BOOL WINAPI HookKbState(PBYTE ks)
{
    Note("GetKeyboardState", -1, _ReturnAddress(), false);
    return g_nextKbState(ks);
}

static void PolledTest(bool control)
{
    std::printf("== polled keys: %s\n", control ? "CONTROL run from a folder the filter does not exempt" : "the runtime in a SKSE\\Plugins\\Magelight folder");
    UseUs();
    PVOID self = nullptr;
    RtlPcToFileHeader(reinterpret_cast<PVOID>(&PolledTest), &self);
    g_self = self;
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    void* ks = reinterpret_cast<void*>(GetProcAddress(user32, "GetKeyState"));
    void* as = reinterpret_cast<void*>(GetProcAddress(user32, "GetAsyncKeyState"));
    void* kb = reinterpret_cast<void*>(GetProcAddress(user32, "GetKeyboardState"));
    if (MH_Initialize() != MH_OK || MH_CreateHook(ks, reinterpret_cast<void*>(&HookKeyState), reinterpret_cast<void**>(&g_nextKeyState)) != MH_OK ||
        MH_CreateHook(as, reinterpret_cast<void*>(&HookAsync), reinterpret_cast<void**>(&g_nextAsync)) != MH_OK ||
        MH_CreateHook(kb, reinterpret_cast<void*>(&HookKbState), reinterpret_cast<void**>(&g_nextKbState)) != MH_OK ||
        MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        Expect("MinHook hooks installed", "no", "yes");
        return;
    }
    const std::wstring wc = ModulePath(GetModuleHandleW(L"WebCore.dll"));
    std::printf("  WebCore: %ls\n", wc.c_str());
    struct Seq { const char* name; std::vector<HostMsg> q; const char* code; const char* want; const char* hiddenWant; };
    const std::vector<Seq> seqs = {
        { "Ctrl+A", { { WM_KEYDOWN, VK_CONTROL, KL(0x1D, false, false), In::kKbNumLock | In::kKbLCtrl },
                      { WM_KEYDOWN, 'A', KL(0x1E, false, false), In::kKbNumLock | In::kKbLCtrl },
                      { WM_KEYUP, 'A', KL(0x1E, false, true), In::kKbNumLock | In::kKbLCtrl },
                      { WM_KEYUP, VK_CONTROL, KL(0x1D, false, true), In::kKbNumLock } }, "KeyA", "\"a\"|KeyA|L0|C", "\"a\"|KeyA|L0|" },
        { "Shift+a", { { WM_KEYDOWN, VK_SHIFT, KL(0x2A, false, false), In::kKbNumLock | In::kKbLShift },
                       { WM_KEYDOWN, 'A', KL(0x1E, false, false), In::kKbNumLock | In::kKbLShift },
                       { WM_CHAR, 'A', KL(0x1E, false, false), In::kKbNumLock | In::kKbLShift },
                       { WM_KEYUP, 'A', KL(0x1E, false, true), In::kKbNumLock | In::kKbLShift },
                       { WM_KEYUP, VK_SHIFT, KL(0x2A, false, true), In::kKbNumLock } }, "KeyA", "\"A\"|KeyA|L0|S", "\"a\"|KeyA|L0|" },
        { "Alt (sys)", { { WM_SYSKEYDOWN, VK_MENU, KL(0x38, false, false, false, true), In::kKbNumLock | In::kKbLAlt },
                         { WM_SYSKEYUP, VK_MENU, KL(0x38, false, true), In::kKbNumLock } }, "AltLeft", "\"Alt\"|AltLeft|L1|A", "\"Alt\"|AltLeft|L1|" },
    };
    for (const Seq& s : seqs) {
        Js("var t=document.getElementById('t');t.value='hello';t.focus();t.setSelectionRange(5,5);L.length=0;"); Pump();
        ThreadAllUp();
        g_reads.clear();
        for (const HostMsg& e : s.q) {
            g_record = true;
            const KeyEvent evt = In::MakeKeyEvent(TypeOf(e.msg), e.w, e.l, e.msg == WM_SYSKEYDOWN || e.msg == WM_SYSKEYUP, e.keys);
            g_record = false;
            g_v->FireKeyEvent(evt);
            Pump(1);
        }
        Pump();
        int hidden = 0, byRuntime = 0;
        std::string fromWebCore;
        for (const Read& r : g_reads) {
            if (r.hidden) ++hidden;
            if (r.base != g_self) {
                ++byRuntime;
                std::wstring p = ModulePath(r.base);
                const auto sl = p.find_last_of(L"\\/");
                char line[160];
                std::snprintf(line, sizeof line, " %s(%s)%s from %ls", r.fn, r.vk < 0 ? "-" : (std::to_string(r.vk)).c_str(),
                              r.hidden ? " HIDDEN" : "", (sl == std::wstring::npos ? p : p.substr(sl + 1)).c_str());
                if (fromWebCore.size() < 1200) fromWebCore += line;
            }
        }
        std::printf("  %-10s %d read(s) by the runtime while constructing:%s\n", s.name, byRuntime, fromWebCore.c_str());
        if (!control) {
            Expect(std::string("polled: ") + s.name + " reads hidden", std::to_string(hidden), "0");
            Expect(std::string("polled: ") + s.name + " keydown", Js(std::string("KEV('keydown','") + s.code + "')"), s.want);
        } else {
            Expect(std::string("polled control: ") + s.name + " reads hidden", hidden > 0 ? "some" : "none", "some");
            Expect(std::string("polled control: ") + s.name + " keydown loses its modifier",
                   Js(std::string("KEV('keydown','") + s.code + "')"), s.hiddenWant);
        }
    }
    MH_DisableHook(MH_ALL_HOOKS);
    MH_Uninitialize();
}
#endif

// ── release: what the host sends when focus goes (DrainInputQueue's releaseKeys / releaseButtons) ──
static void Mouse(MouseEvent::Type t, int x, int y, MouseEvent::Button b = MouseEvent::kButton_None)
{
    MouseEvent e{ t, x, y, b };
    g_v->FireMouseEvent(e);
    Pump(1);
}
static void MClear() { Js("L.length=0"); }
static void MDump(const char* what) { Pump(); std::printf("  %-34s %s\n", what, Js("M()").c_str()); }

static void ReleaseTest()
{
    std::printf("== release: key-ups for held modifiers and releases for held buttons\n");
    UseUs();
    using M = MouseEvent;
    auto click = [&]() { MClear(); Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left); Mouse(M::kType_MouseUp, 60, 320, M::kButton_Left); Pump(); };
    struct Held { const char* name; std::uint16_t bit; const char* code; const char* mods; };
    const Held held[] = {
        { "ShiftLeft", In::kKbLShift, "ShiftLeft", "S" }, { "ShiftRight", In::kKbRShift, "ShiftRight", "S" },
        { "ControlLeft", In::kKbLCtrl, "ControlLeft", "C" }, { "ControlRight", In::kKbRCtrl, "ControlRight", "C" },
        { "AltLeft", In::kKbLAlt, "AltLeft", "A" }, { "AltRight", In::kKbRAlt, "AltRight", "A" },
    };
    for (const Held& h : held) {
        Wait(600);
        int i = 0;
        while ((1u << i) != h.bit) ++i;
        ThreadAllUp();
        Js("L.length=0"); Pump();
        const std::uint16_t keys = static_cast<std::uint16_t>(In::kKbNumLock | h.bit);
        const bool sys = h.bit == In::kKbLAlt || h.bit == In::kKbRAlt;
        FireHost({ static_cast<UINT>(sys ? WM_SYSKEYDOWN : WM_KEYDOWN), static_cast<WPARAM>(In::kModifierMsgVk[i]),
                   In::SyntheticKeyLParam(static_cast<UINT>(In::kModifierVk[i]), false), keys });
        click();
        Expect(std::string("release: click while ") + h.name + " held", Js("(function(){for(var i=0;i<L.length;i++)if(L[i].t=='click')return mods(L[i]);return 'none';})()"), h.mods);
        Wait(600);
        Js("L.length=0"); Pump();
        // The host's release: the side-neutral key with that side's scancode, the bits without it.
        FireHost({ WM_KEYUP, static_cast<WPARAM>(In::kModifierMsgVk[i]),
                   In::SyntheticKeyLParam(static_cast<UINT>(In::kModifierVk[i]), true), In::kKbNumLock });
        Expect(std::string("release: ") + h.name + " key-up", Js(std::string("KEV('keyup','") + h.code + "').split('|').slice(1).join('|')"),
               std::string(h.code) + "|L" + (h.bit & (In::kKbLShift | In::kKbLCtrl | In::kKbLAlt) ? "1" : "2") + "|");
        click();
        Expect(std::string("release: click after ") + h.name + "'s release", Js("(function(){for(var i=0;i<L.length;i++)if(L[i].t=='click')return mods(L[i]);return 'none';})()"), "");
    }
    // A held button released at the last position the view was sent, after the pointer went elsewhere.
    Wait(700);
    MClear();
    Mouse(M::kType_MouseMoved, 60, 320);
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
    Mouse(M::kType_MouseMoved, 900, 700);   // the captured view is sent the move outside it
    Mouse(M::kType_MouseUp, 900, 700, M::kButton_Left);
    Mouse(M::kType_MouseMoved, 70, 330);
    Pump();
    Expect("release: buttons after a press, an outside move and its release",
           Js("(function(){var o=L.filter(function(o){return o.t=='mousemove';});return String(o.length?o[o.length-1].bs:'none');})()"), "0");
    Expect("release: the outside release reached the page", Js("String(CNT('mouseup'))"), "1");
}

// ── leave: the move the host sends a view the pointer left ───────────────
static void LeaveTest()
{
    std::printf("== leave: MouseMoved(-1,-1) on a view the pointer left\n");
    using M = MouseEvent;
    Mouse(M::kType_MouseMoved, 60, 320);
    Pump();
    Expect("leave: over #btn, :hover", Js("String(document.getElementById('btn').matches(':hover'))"), "true");
    MClear();
    Mouse(M::kType_MouseMoved, -1, -1);
    Pump();
    Expect("leave: after the leave, :hover", Js("String(document.getElementById('btn').matches(':hover'))"), "false");
    Expect("leave: mouseleave on #btn", Js("String(L.filter(function(o){return o.t=='mouseleave'&&o.tg=='btn';}).length)"), "1");
    MClear();
    Mouse(M::kType_MouseMoved, 60, 320);
    Pump();
    Expect("leave: back over #btn, :hover", Js("String(document.getElementById('btn').matches(':hover'))"), "true");
}

// ── guard: the page core's pointer guard ─────────────────────────────────
static void GuardTest()
{
    using M = MouseEvent;
    std::printf("== guard: Input::kPointerGuardScript\n");
    // Without the guard, then with its middle-mousedown half alone, then whole.
    auto run = [&](const char* tag, int guard) {
        NewView();
        if (guard == 1) Js("window.addEventListener('mousedown',function(e){if(e.button===1&&e.isTrusted)e.preventDefault();},true);");
        if (guard == 2) Js(In::kPointerGuardScript);
        Pump();
        struct B { const char* name; M::Button b; };
        const B kinds[] = { { "left", M::kButton_Left }, { "middle", M::kButton_Middle }, { "right", M::kButton_Right },
                            { "back", M::kButton_Back }, { "forward", M::kButton_Forward } };
        for (const B& k : kinds) {
            Wait(700);
            Js("window.__pb=0;location.hash='';L.length=0;"); Pump();
            Mouse(M::kType_MouseMoved, 50, 410);
            Mouse(M::kType_MouseDown, 50, 410, k.b); Mouse(M::kType_MouseUp, 50, 410, k.b);
            Mouse(M::kType_MouseMoved, 600, 470);   // a middle click's autoscroll ends on the next press: one away from the targets
            Mouse(M::kType_MouseDown, 600, 470, M::kButton_Left); Mouse(M::kType_MouseUp, 600, 470, M::kButton_Left);
            Wait(700);
            Mouse(M::kType_MouseMoved, 190, 410);
            Mouse(M::kType_MouseDown, 190, 410, k.b); Mouse(M::kType_MouseUp, 190, 410, k.b);
            Pump(5);
            const std::string got = "onclick " + Js("String(window.__pb)") + ", link " + Js("JSON.stringify(location.hash)") +
                ", click " + Js("String(L.filter(function(o){return o.t=='click'&&o.b!==0;}).length)") +
                ", auxclick " + Js("String(L.filter(function(o){return o.t=='auxclick';}).length)") +
                ", contextmenu " + Js("String(CNT('contextmenu'))");
            if (guard == 2) {
                const char* want = k.b == M::kButton_Left ? "onclick 1, link \"#went\", click 0, auxclick 0, contextmenu 0"
                                 : k.b == M::kButton_Right ? "onclick 0, link \"\", click 0, auxclick 0, contextmenu 2"
                                 : "onclick 0, link \"\", click 0, auxclick 2, contextmenu 0";
                Expect(std::string("guard: ") + k.name + " on <button onclick> then <a href>", got, want);
            } else {
                std::printf("  %-14s %-8s %s\n", tag, k.name, got.c_str());
            }
            Mouse(M::kType_MouseMoved, 600, 470);
            Mouse(M::kType_MouseDown, 600, 470, M::kButton_Left); Mouse(M::kType_MouseUp, 600, 470, M::kButton_Left);
        }
        // A middle click over a scroller, then moves and a left click.
        Wait(700);
        Js("document.getElementById('inner').scrollTop=0;L.length=0;"); Pump();
        Mouse(M::kType_MouseMoved, 100, 150);
        Mouse(M::kType_MouseDown, 100, 150, M::kButton_Middle); Mouse(M::kType_MouseUp, 100, 150, M::kButton_Middle);
        for (int i = 0; i < 5; ++i) Mouse(M::kType_MouseMoved, 100, 150 + 20 * i);
        Pump(10);
        const std::string scrolled = Js("String(document.getElementById('inner').scrollTop)");
        Wait(700);
        MClear();
        Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left); Mouse(M::kType_MouseUp, 60, 320, M::kButton_Left);
        Pump();
        const std::string next = Js("L.filter(function(o){return o.t=='mousedown'||o.t=='mouseup'||o.t=='click';}).map(function(o){return o.t;}).join(' ')");
        if (guard == 2) {
            Expect("guard: middle over a scroller, then moves: scrollTop", scrolled, "0");
            Expect("guard: the next left click", next, "mousedown mouseup click");
        } else {
            std::printf("  %-14s middle over a scroller then moves: scrollTop %s; the next left click: %s\n", tag, scrolled.c_str(), next.c_str());
        }
        // The page's own listeners still see the side buttons' presses and releases.
        if (guard == 2) {
            Wait(700);
            MClear();
            Mouse(M::kType_MouseDown, 60, 320, M::kButton_Back); Mouse(M::kType_MouseUp, 60, 320, M::kButton_Back);
            Pump();
            Expect("guard: back press and release reach the page", Js("M()"),
                   "mousedown{b3 bs8 d1 60,320 btn} mouseup{b3 bs0 d1 60,320 btn} auxclick*{b3 bs0 d1 60,320 btn}");
        }
        // Two presses of one button 80 ms apart over an element with a dblclick handler: WebKit fires dblclick for
        // any button whose second click it counts, the stopped click's included; a browser, for the primary only.
        Js("window.__db=0;document.getElementById('btn').addEventListener('dblclick',function(){window.__db++;});");
        for (const B& k : kinds) {
            Wait(700);
            Js("window.__db=0;L.length=0;"); Pump();
            Mouse(M::kType_MouseMoved, 60, 320);
            Mouse(M::kType_MouseDown, 60, 320, k.b); Mouse(M::kType_MouseUp, 60, 320, k.b);
            Wait(80);
            Mouse(M::kType_MouseDown, 60, 320, k.b); Mouse(M::kType_MouseUp, 60, 320, k.b);
            Pump(5);
            const std::string got = "dblclick handler " + Js("String(window.__db)") + ", dblclick " + Js("String(CNT('dblclick'))");
            if (guard == 2) {
                Expect(std::string("guard: two ") + k.name + " presses 80 ms apart on <div ondblclick>", got,
                       k.b == M::kButton_Left ? "dblclick handler 1, dblclick 1" : "dblclick handler 0, dblclick 0");
            } else {
                std::printf("  %-14s %-8s two presses 80 ms apart: %s\n", tag, k.name, got.c_str());
            }
        }
    };
    run("no guard", 0);
    run("mousedown only", 1);
    run("guard", 2);
    // Alt+x with an accesskey="x" element: what a page now gets for Alt+key (informational).
    NewView();
    Js("window.__ak=0;L.length=0;"); Pump();
    UseUs();
    ThreadAllUp();
    FireHost({ WM_SYSKEYDOWN, VK_MENU, KL(0x38, false, false, false, true), In::kKbNumLock | In::kKbLAlt });
    FireHost({ WM_SYSKEYDOWN, 'X', KL(0x2D, false, false, false, true), In::kKbNumLock | In::kKbLAlt });
    FireHost({ WM_SYSKEYUP, 'X', KL(0x2D, false, true), In::kKbNumLock | In::kKbLAlt });
    FireHost({ WM_SYSKEYUP, VK_MENU, KL(0x38, false, true), In::kKbNumLock });
    Pump();
    std::printf("  Alt+x with <button accesskey=x>: its onclick ran %s time(s); %s\n", Js("String(window.__ak)").c_str(), Js("K()").c_str());
}

// ── contextmenu: the guard's context-menu half, as the host runs it ──
// The guard goes in at the main frame's window-object-ready, before any page script, as InstallBridgeShims runs it,
// and before each right release, Menu key and F10 the host's re-arm runs (Input::ArmsMenuGuard, kArmMenuGuardScript).
// kMenuPage's fields sit in the main frame and in iframes made each way a page makes one: srcdoc, about:blank filled
// through innerHTML, document.write, a srcdoc frame inside the written one, a data: URL and a sandboxed srcdoc (both
// scriptable from a file: page, so armed by load). kMenuPage2's frames no load arms: one rewritten in its own load
// handler, one opened and never closed, one in a shadow root, one made just before a right release with no press, then
// the page's own document.open; only the re-arm covers them. kMenuPage3 has no script, so no page core until the
// re-arm's script. Without its cover each case faults, but #ti and the frame whose own listener cancels (the page cancels
// the event itself); `menufault` (no guard, the main textarea) and `armfault` (the guard but no re-arm, the unclosed
// frame) keep two of them proving it, each in a process of its own, since nothing may run after a fault.
static const char* kMenuPage = R"(<!doctype html><html><head><style>
body{margin:0;font:14px sans-serif}
#ta{position:absolute;left:10px;top:10px;width:400px;height:120px}
#ti{position:absolute;left:10px;top:150px;width:300px;height:24px}
#ce{position:absolute;left:10px;top:380px;width:400px;height:60px}
</style></head><body>
<textarea id="ta">Write the guidelines here, with some words to select.</textarea>
<input id="ti" value="a line of plain text">
<div id="ce" contenteditable="true">editable div text here</div>
<iframe id="fr" style="position:absolute;left:450px;top:10px;width:230px;height:130px;border:0" srcdoc="<textarea id='ta2' style='position:absolute;left:5px;top:5px;width:200px;height:100px'>words inside the frame to select</textarea>"></iframe>
<iframe id="frd" style="position:absolute;left:10px;top:200px;width:200px;height:70px;border:0" src="data:text/html,<textarea id='ta6' style='position:absolute;left:5px;top:5px;width:180px;height:40px'>data words to select</textarea>"></iframe>
<iframe id="frs" sandbox="allow-scripts" style="position:absolute;left:220px;top:200px;width:200px;height:70px;border:0" srcdoc="<textarea id='ta7' style='position:absolute;left:5px;top:5px;width:180px;height:40px'>sandboxed words to select</textarea>"></iframe>
<iframe id="frp" style="position:absolute;left:10px;top:290px;width:200px;height:70px;border:0" srcdoc="<script>addEventListener('contextmenu',function(e){e.preventDefault();},true);</script><textarea id='ta8' style='position:absolute;left:5px;top:5px;width:180px;height:40px'>cancelled words to select</textarea>"></iframe>
<script>
document.getElementById('ti').addEventListener('contextmenu',function(e){e.preventDefault();});
var f2=document.createElement('iframe');f2.id='fr2';f2.style.cssText='position:absolute;left:450px;top:150px;width:230px;height:80px;border:0';document.body.appendChild(f2);
f2.contentDocument.body.innerHTML="<textarea id='ta3' style='position:absolute;left:5px;top:5px;width:200px;height:60px'>portal words to select</textarea>";
var f3=document.createElement('iframe');f3.id='fr3';f3.style.cssText='position:absolute;left:450px;top:240px;width:230px;height:130px;border:0';document.body.appendChild(f3);
var d3=f3.contentDocument;d3.open();d3.write("<body style='margin:0'><textarea id='ta4' style='position:absolute;left:5px;top:5px;width:200px;height:40px'>written words to select</textarea><iframe id='fr5' style='position:absolute;left:0;top:55px;width:220px;height:70px;border:0' srcdoc=\"<textarea id='ta5' style='position:absolute;left:5px;top:5px;width:200px;height:40px'>nested words to select</textarea>\"></iframe></body>");d3.close();
</script></body></html>)";

static const char* kMenuPage2 = R"(<!doctype html><html><head><style>
body{margin:0;font:14px sans-serif}
</style></head><body>
<script>
function frame(id,top){var f=document.createElement('iframe');f.id=id;f.style.cssText='position:absolute;left:10px;top:'+top+'px;width:300px;height:80px;border:0';return f;}
function ta(id,words){return "<textarea id='"+id+"' style='position:absolute;left:5px;top:5px;width:280px;height:60px'>"+words+"</textarea>";}
var fB=frame('fB',10);document.body.appendChild(fB);
var dB=fB.contentDocument;dB.open();dB.write(ta('taB','unclosed words to select'));
var fA=frame('fA',100);
fA.onload=function(){if(fA.done)return;fA.done=1;var d=fA.contentDocument;d.open();d.write(ta('taA','rewritten words to select'));d.close();};
document.body.appendChild(fA);
var h=document.createElement('div');h.id='sh';h.style.cssText='position:absolute;left:10px;top:200px;width:300px;height:80px';document.body.appendChild(h);
h.attachShadow({mode:'open'}).innerHTML="<iframe id='fC' style='width:300px;height:80px;border:0' srcdoc=\""+ta('taC','shadow words to select')+"\"></iframe>";
</script></body></html>)";

static const char* kMenuPage3 = R"(<!doctype html><html><body style="margin:0">
<textarea id="taS" style="position:absolute;left:10px;top:10px;width:300px;height:60px">scriptless words to select</textarea>
</body></html>)";

// A fault inside WebKit, caught. Nothing may run in the process after one.
static DWORD FireMouseSeh(View* v, const MouseEvent& e)
{
    __try { v->FireMouseEvent(e); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
}
static DWORD FireKeySeh(View* v, const KeyEvent& e)
{
    __try { v->FireKeyEvent(e); return 0; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return GetExceptionCode(); }
}

// One case: "fault" when WebKit faulted, else what the documents' own listeners saw (the target's id and the event's
// defaultPrevented as the page reads it). A fault ends the run here.
static void MenuResult(const std::string& name, DWORD fault, const std::string& want)
{
    if (!fault) {
        Pump(3);
        Expect(name, Js("CM.join(',')"), want);
        return;
    }
    std::printf("  %s: WebKit fault 0x%08lX\n", name.c_str(), static_cast<unsigned long>(fault));
    Expect(name, "fault", want);
    std::fflush(stdout);
    ExitProcess(static_cast<UINT>(g_fails));
}

// A listener on every document, open shadow roots' frames included, after the guard's window one, as a page's own.
static const char* kMenuRecorder =
    "window.CM=window.CM||[];CM.length=0;function rec(w){try{w.document.addEventListener('contextmenu',function(e){"
    "CM.push((e.target.id||e.target.tagName)+':'+e.defaultPrevented);});recIn(w.document);}catch(x){}}"
    "function recIn(r){var n=r.querySelectorAll('*');for(var i=0;i<n.length;i++){if(n[i].shadowRoot)recIn(n[i].shadowRoot);"
    "var c=n[i].contentWindow;if(c)rec(c);}}rec(window);";

enum class MenuRun { Guard, NoGuard, NoArm };

// The host's re-arm before `msg` (DrainInputQueue's ArmMenuGuard), skipped when the run is NoArm.
static void MenuHostArm(MenuRun run, UINT msg, WPARAM w)
{
    if (run != MenuRun::NoArm && In::ArmsMenuGuard(msg, w)) Js(In::kArmMenuGuardScript);
}

// A right press and release at (x, y) after `select` selects text in the element `el` names.
static DWORD MenuRightClick(MenuRun run, const char* el, const char* select, int x, int y)
{
    using M = MouseEvent;
    Wait(700);
    Mouse(M::kType_MouseMoved, x, y);
    Mouse(M::kType_MouseDown, x, y, M::kButton_Left);
    Mouse(M::kType_MouseUp, x, y, M::kButton_Left);
    Js(std::string("CM.length=0;var e=") + el + ";" + select);
    Pump();
    MenuHostArm(run, WM_RBUTTONDOWN, 0);
    DWORD fault = FireMouseSeh(g_v.get(), M{ M::kType_MouseDown, x, y, M::kButton_Right });
    if (!fault) {
        Pump(1);
        MenuHostArm(run, WM_RBUTTONUP, 0);
        fault = FireMouseSeh(g_v.get(), M{ M::kType_MouseUp, x, y, M::kButton_Right });
    }
    return fault;
}

static void ContextMenuTest(MenuRun run)
{
    const char* textSel = "e.focus();e.setSelectionRange(0,5);";
    struct F { const char* name; const char* want; const char* el; const char* select; int x, y; };
    if (run != MenuRun::NoArm) {
        std::printf("== contextmenu: selected text in a field, %s\n",
                    run == MenuRun::Guard ? "the guard and the host's re-arm" : "NO guard (a fault passes)");
        NewView(kMenuPage, "file:///menu.html", run == MenuRun::Guard ? In::kPointerGuardScript : nullptr);
        Js(kMenuRecorder);
        // The page sees no cancellation but its own (#ti's listener cancels).
        const F fields[] = {
            { "a textarea", "ta:false", "document.getElementById('ta')", textSel, 30, 20 },
            { "an input whose page cancels", "ti:true", "document.getElementById('ti')", textSel, 30, 160 },
            { "a contenteditable", "ce:false", "document.getElementById('ce')",
              "var r=document.createRange();r.setStart(e.firstChild,0);r.setEnd(e.firstChild,8);var s=getSelection();"
              "s.removeAllRanges();s.addRange(r);", 30, 390 },
            { "a srcdoc iframe", "ta2:false", "document.getElementById('fr').contentDocument.getElementById('ta2')",
              textSel, 470, 22 },
            { "an innerHTML iframe", "ta3:false", "document.getElementById('fr2').contentDocument.getElementById('ta3')",
              textSel, 470, 162 },
            { "a written iframe", "ta4:false", "document.getElementById('fr3').contentDocument.getElementById('ta4')",
              textSel, 470, 252 },
            { "an iframe in a written one", "ta5:false",
              "document.getElementById('fr3').contentDocument.getElementById('fr5').contentDocument.getElementById('ta5')",
              textSel, 470, 307 },
            { "a data: iframe", "ta6:false", "document.getElementById('frd').contentDocument.getElementById('ta6')",
              textSel, 30, 212 },
            { "a sandboxed iframe", "ta7:false", "document.getElementById('frs').contentDocument.getElementById('ta7')",
              textSel, 240, 212 },
            // Its own window listener, added before the frame was armed, runs ahead of the guard and cancels.
            { "an iframe whose own listener cancels first", "ta8:true",
              "document.getElementById('frp').contentDocument.getElementById('ta8')", textSel, 30, 302 },
        };
        for (const F& f : fields) {
            const DWORD fault = MenuRightClick(run, f.el, f.select, f.x, f.y);
            MenuResult(std::string("contextmenu: right-click in ") + f.name, fault,
                       run == MenuRun::Guard ? std::string(f.want) : std::string("fault"));
            if (run != MenuRun::Guard) return;
        }
        // The keyboard's ways to the same menu, through the host's key path: the Menu key, and Shift+F10.
        const std::uint16_t nl = In::kKbNumLock, sh = In::kKbNumLock | In::kKbLShift;
        struct K { const char* name; HostMsg seq[4]; int n; };
        const K keys[] = {
            { "the Menu key", { { WM_KEYDOWN, VK_APPS, In::SyntheticKeyLParam(VK_APPS, false), nl },
                                { WM_KEYUP, VK_APPS, In::SyntheticKeyLParam(VK_APPS, true), nl } }, 2 },
            { "Shift+F10", { { WM_KEYDOWN, VK_SHIFT, KL(0x2A, false, false), sh },
                             { WM_SYSKEYDOWN, VK_F10, KL(0x44, false, false), sh },
                             { WM_SYSKEYUP, VK_F10, KL(0x44, false, true), sh },
                             { WM_KEYUP, VK_SHIFT, KL(0x2A, false, true), nl } }, 4 },
        };
        for (const K& k : keys) {
            Wait(700);
            Js("CM.length=0;var e=document.getElementById('ta');e.focus();e.setSelectionRange(0,5);");
            Pump();
            ThreadAllUp();
            DWORD fault = 0;
            for (int i = 0; i < k.n && !fault; ++i) {
                MenuHostArm(run, k.seq[i].msg, k.seq[i].w);
                fault = FireKeySeh(g_v.get(), HostKeyEvent(k.seq[i]));
                Pump(1);
            }
            MenuResult(std::string("contextmenu: ") + k.name + " in a textarea", fault, "ta:false");
        }
        // A page's own dispatch: WebKit runs the default for it too. A fault here cannot be caught (it is inside
        // EvaluateScript), so it ends the process: the run's exit code reports it.
        Wait(700);
        Js("CM.length=0;var e=document.getElementById('ta');e.focus();e.setSelectionRange(0,5);");
        Pump();
        const std::string ret = Js("String(document.getElementById('ta').dispatchEvent(new MouseEvent('contextmenu',"
                                   "{bubbles:true,cancelable:true,button:2,clientX:30,clientY:20})))");
        Pump(3);
        Expect("contextmenu: a page's own dispatch (dispatchEvent's return, then what the page saw)",
               ret + " " + Js("CM.join(',')"), "false ta:false");
        // One not cancelable, whose default cannot be cancelled: the wrapped dispatchEvent sends a cancelable copy, and
        // returns true, as a dispatch that cannot be cancelled does.
        Wait(700);
        Js("CM.length=0;var e=document.getElementById('ta');e.focus();e.setSelectionRange(0,5);");
        Pump();
        const std::string retNc = Js("String(document.getElementById('ta').dispatchEvent(new MouseEvent('contextmenu',"
                                     "{bubbles:true,button:2,clientX:30,clientY:20})))");
        Pump(3);
        Expect("contextmenu: a page's own dispatch, not cancelable (dispatchEvent's return, then what the page saw)",
               retNc + " " + Js("CM.join(',')"), "true ta:false");
    }

    // Frames no load arms.
    std::printf("== contextmenu: frames no load arms, %s\n",
                run == MenuRun::NoArm ? "WITHOUT the host's re-arm (a fault passes)" : "the host's re-arm");
    NewView(kMenuPage2, "file:///menu2.html", run == MenuRun::NoGuard ? nullptr : In::kPointerGuardScript);
    Js(kMenuRecorder);
    const F frames[] = {
        { "a frame opened and never closed", "taB:false",
          "document.getElementById('fB').contentDocument.getElementById('taB')", textSel, 30, 22 },
        { "a frame rewritten in its own load", "taA:false",
          "document.getElementById('fA').contentDocument.getElementById('taA')", textSel, 30, 112 },
        { "a frame in a shadow root", "taC:false",
          "document.getElementById('sh').shadowRoot.getElementById('fC').contentDocument.getElementById('taC')",
          textSel, 30, 212 },
    };
    for (const F& f : frames) {
        const DWORD fault = MenuRightClick(run, f.el, f.select, f.x, f.y);
        MenuResult(std::string("contextmenu: right-click in ") + f.name, fault,
                   run == MenuRun::Guard ? std::string(f.want) : std::string("fault"));
        if (run != MenuRun::Guard) return;
    }
    // A right release with no press before it (a button held as UI mode began, a press the input queue dropped), in a
    // frame made just now, so only the re-arm before that release can reach it.
    {
        using M = MouseEvent;
        Wait(700);
        Js("var fE=frame('fE',290);document.body.appendChild(fE);var dE=fE.contentDocument;dE.open();"
           "dE.write(ta('taE','released words to select'));");
        Pump(5);
        Js(kMenuRecorder);
        Js("CM.length=0;var e=document.getElementById('fE').contentDocument.getElementById('taE');" + std::string(textSel));
        Pump();
        MenuHostArm(run, WM_RBUTTONUP, 0);
        MenuResult("contextmenu: a right release with no press, in a frame made just now",
                   FireMouseSeh(g_v.get(), M{ M::kType_MouseUp, 30, 302, M::kButton_Right }), "taE:false");
    }
    // The page's own document.open: a new document in the same window, every listener gone, no new window object.
    Js("document.open();document.write(\"<textarea id='taD' style='position:absolute;left:10px;top:10px;width:300px;"
       "height:60px'>reopened words to select</textarea>\");document.close();");
    Pump(5);
    Js(kMenuRecorder);
    MenuResult("contextmenu: right-click after the page's own document.open",
               MenuRightClick(run, "document.getElementById('taD')", textSel, 30, 22), "taD:false");

    // A page with no script of its own has no window object, so no page core, until a script runs there: the host's
    // re-arm is its first. The text is selected with Ctrl+A so that no script runs before it.
    {
        using M = MouseEvent;
        std::printf("== contextmenu: a page with no script\n");
        NewView(kMenuPage3, "file:///menu3.html", In::kPointerGuardScript);
        Wait(700);
        Mouse(M::kType_MouseMoved, 30, 22);
        Mouse(M::kType_MouseDown, 30, 22, M::kButton_Left);
        Mouse(M::kType_MouseUp, 30, 22, M::kButton_Left);
        ThreadAllUp();
        const std::uint16_t nl = In::kKbNumLock, ct = In::kKbNumLock | In::kKbLCtrl;
        const HostMsg selectAll[] = { { WM_KEYDOWN, VK_CONTROL, KL(0x1D, false, false), ct },
                                      { WM_KEYDOWN, 'A', KL(0x1E, false, false), ct },
                                      { WM_KEYUP, 'A', KL(0x1E, false, true), ct },
                                      { WM_KEYUP, VK_CONTROL, KL(0x1D, false, true), nl } };
        for (const HostMsg& m : selectAll) { g_v->FireKeyEvent(HostKeyEvent(m)); Pump(1); }
        DWORD fault = FireMouseSeh(g_v.get(), M{ M::kType_MouseDown, 30, 22, M::kButton_Right });
        if (!fault) {
            Pump(1);
            MenuHostArm(run, WM_RBUTTONUP, 0);
            Js(kMenuRecorder);
            fault = FireMouseSeh(g_v.get(), M{ M::kType_MouseUp, 30, 22, M::kButton_Right });
        }
        MenuResult("contextmenu: right-click on text selected with Ctrl+A", fault, "taS:false");
    }
}

// ── routes: Input::PointerRoutes, as DrainInputQueue drives it ───────────
// Views are ids (1 the page, 2 the keyboard page, 3 another); `hit` is the view under a source's point. Each step
// does what the drain does: the target is the source's pressed view, else the hit; the hover is noted, then the event.
struct Router {
    In::PointerRoutes r;
    std::string left;   // the leaves and tooltip leaves the steps sent, in order
    std::uint64_t Target(unsigned src, std::uint64_t hit) const { const std::uint64_t c = r.Captured(src); return c ? c : hit; }
    void Hover(unsigned src, std::uint64_t view)
    {
        const In::PointerRoutes::Left g = r.Hover(src, view);
        if (g.tooltip) left += "tip" + std::to_string(g.tooltip) + " ";
        if (g.leave) left += "leave" + std::to_string(g.leave) + " ";
    }
    std::uint64_t Move(unsigned src, std::uint64_t hit, int x = 0, int y = 0)
    {
        const std::uint64_t t = Target(src, hit);
        Hover(src, t);
        r.Moved(src, t, x, y);
        return t;
    }
    std::uint64_t Down(unsigned src, std::uint64_t hit, int button = MouseEvent::kButton_Left, int x = 0, int y = 0)
    {
        const std::uint64_t t = Target(src, hit);
        Hover(src, t);
        r.Press(src, t, button, x, y);
        return t;
    }
    std::uint64_t Up(unsigned src, std::uint64_t hit, int button = MouseEvent::kButton_Left, int x = 0, int y = 0)
    {
        const std::uint64_t t = Target(src, hit);
        r.Release(src, t, button, x, y);
        return t;
    }
    std::string Left() { std::string s = left; left.clear(); return s.empty() ? "none" : s.substr(0, s.size() - 1); }
};

static void RoutesTest()
{
    std::printf("== routes: Input::PointerRoutes\n");
    const unsigned M = In::kPointerMouse, H0 = In::kPointerHand0, H1 = In::kPointerHand1;
    auto S = [](std::uint64_t v) { return std::to_string(v); };
    {
        // Hand 1 holds a key on the keyboard page (2); hand 0's ray rests on the page (1) and jitters.
        Router g;
        g.Move(H0, 1); g.Move(H1, 2); g.Left();
        g.Down(H1, 2, MouseEvent::kButton_Left, 40, 30);
        std::string to;
        for (int i = 0; i < 4; ++i) to += S(g.Move(H0, 1, 100 + i, 200)) + (i < 3 ? " " : "");
        Expect("routes: hand 0's moves while hand 1 holds a key", to, "1 1 1 1");
        Expect("routes: and the keyboard page gets no leave", g.Left(), "none");
        Expect("routes: hand 1's moves off the keyboard stay with it", S(g.Move(H1, 1, 500, 30)), "2");
        Expect("routes: hand 0's press goes where it points", S(g.Down(H0, 1)), "1");
        Expect("routes: hand 0's release", S(g.Up(H0, 2)), "1");
        Expect("routes: hand 1 still holds the keyboard page", S(g.r.Captured(H1)), "2");
        Expect("routes: hand 1's release, over the page", S(g.Up(H1, 1, MouseEvent::kButton_Left, 500, 30)), "2");
        Expect("routes: nobody holds a press", S(g.r.Captured(H0)) + " " + S(g.r.Captured(H1)), "0 0");
        g.Left();
        g.Move(H1, 1);
        Expect("routes: hand 1 on to the page, the keyboard page left", g.Left(), "tip2 leave2");
    }
    {
        // Two hands on two views, both rays moving every frame: no leave either way.
        Router g;
        g.Move(H0, 1); g.Move(H1, 2); g.Left();
        for (int i = 0; i < 4; ++i) { g.Move(H0, 1, i, 0); g.Move(H1, 2, i, 0); }
        Expect("routes: two hands on two views, moving", g.Left(), "none");
        // Both on the page, then one moves to the keyboard page: the page still has a pointer.
        g.Move(H1, 1); g.Left();
        g.Move(H0, 2);
        Expect("routes: one of two hands on a view leaves it", g.Left(), "none");
        g.Move(H1, 3);
        Expect("routes: the last hand on a view leaves it", g.Left(), "tip1 leave1");
    }
    {
        // Two hands press on one view; the second's release keeps the first's press.
        Router g;
        g.Down(H0, 1); g.Down(H1, 1);
        g.Up(H1, 1);
        Expect("routes: two presses on one view, one released", S(g.r.Captured(H0)) + " " + S(g.r.Captured(H1)), "1 0");
        Expect("routes: the other hand's moves stay with its press", S(g.Move(H0, 2)), "1");
        g.Up(H0, 2);
        Expect("routes: then released", S(g.r.Captured(H0)), "0");
    }
    {
        // The flat mouse alone, as before: a drag keeps its view, the move after the release leaves it.
        Router g;
        g.Move(M, 1); g.Left();
        g.Down(M, 1, MouseEvent::kButton_Left, 5, 6);
        Expect("routes: mouse drag over another view", S(g.Move(M, 2, 700, 6)), "1");
        Expect("routes: no leave while held", g.Left(), "none");
        g.Down(M, 2, MouseEvent::kButton_Right, 701, 6);   // the right button too, over another view: the press stays with the first
        Expect("routes: a second button joins the press", S(g.r.Captured(M)), "1");
        g.Up(M, 2, MouseEvent::kButton_Left, 702, 6);
        Expect("routes: one of two buttons up, still held", S(g.r.Captured(M)), "1");
        const In::PointerRoutes::Held h = g.r.TakeHeld(M);
        Expect("routes: the held button taken (focus lost)", S(h.view) + " mask " + S(h.mask) + " at " + S(h.x) + "," + S(h.y),
               "1 mask 8 at 702,6");
        Expect("routes: nothing held after", S(g.r.Captured(M)) + " mask " + S(g.r.TakeHeld(M).mask), "0 mask 0");
        g.Move(M, 2);
        Expect("routes: the next move, over the other view", g.Left(), "tip1 leave1");
    }
    {
        // A pressed view that loses its page: the hold is dropped, the next move leaves it.
        Router g;
        g.Down(H0, 1);
        g.r.Drop(H0);
        Expect("routes: dropped hold", S(g.Move(H0, 2)), "2");
        Expect("routes: the dropped view left", g.Left(), "tip1 leave1");
    }
}

// ── mouse, mouse2, wheel: what Ultralight does (printed) ──────────────────
// The host's input queue as QueueInput keeps it: each message and its pointer source.
struct QMsg { UINT msg; std::uint8_t src; };
static void QPush(std::vector<QMsg>& q, UINT msg, std::uint8_t src, bool marker = false)
{
    const bool tailMove = !q.empty() && q.back().msg == WM_MOUSEMOVE && q.back().src == src;
    switch (In::QueueRule(q.size(), tailMove, msg, marker)) {
    case In::QueueStep::Append: q.push_back({ msg, src }); break;
    case In::QueueStep::ReplaceTail: q.back() = { msg, src }; break;
    case In::QueueStep::Drop: break;
    }
}

static void QueueTest()
{
    std::printf("== queue: Input::QueueRule, the input queue a page frame drains\n");
    const std::uint8_t M = In::kPointerMouse, H0 = In::kPointerHand0;
    auto N = [](std::size_t n) { return std::to_string(n); };
    {
        In::DispatchCost sample;
        sample.Event(WM_MOUSEMOVE, 1);
        sample.Event(WM_MOUSEMOVE, 2);
        sample.Event(WM_LBUTTONDBLCLK, 4);
        sample.Event(WM_XBUTTONUP, 8);
        sample.Event(WM_MOUSEWHEEL, 16);
        sample.Event(WM_SYSKEYDOWN, 32);
        sample.Event(WM_CHAR, 64);
        sample.Event(0, 128);
        sample.hits.Add(0.5);
        Expect("profile: moves and nested hit tests", sample.moves.ms == 3 && sample.moves.count == 2 &&
               sample.hits.ms == 0.5 && sample.hits.count == 1 ? "yes" : "no", "yes");
        Expect("profile: press, release and wheel", sample.buttons.ms == 12 && sample.buttons.count == 2 &&
               sample.scroll.ms == 16 ? "yes" : "no", "yes");
        Expect("profile: keys, chars and markers", sample.keys.ms == 96 && sample.keys.count == 2 &&
               sample.other.ms == 128 ? "yes" : "no", "yes");
        sample = {};
        Expect("profile: reset", N(sample.moves.count + sample.hits.count + sample.other.count), "0");
    }
    {
        In::ButtonReport report;
        report.Observe({}, 10);
        report.Observe({ 1, false, false, 3 }, 3.99);
        Expect("buttons: skip undelivered and fast", N(report.count), "0");
        report.Observe({ 3, false, false, 1.5 }, 4);
        report.Observe({ 7, true, true, 20 }, 21);
        const auto& down = report.slow[0];
        const auto& up = report.slow[1];
        Expect("buttons: press at threshold", report.count == 2 && down.view == 3 && !down.up &&
               !down.captured && down.Outside() == 2.5 ? "yes" : "no", "yes");
        Expect("buttons: captured release", up.view == 7 && up.up && up.captured && up.fire == 20 &&
               up.Outside() == 1 ? "yes" : "no", "yes");
        for (unsigned j = 2; j < report.capacity; ++j) report.Observe({ 2 }, 4);
        report.Observe({ 9, true, false, 51 }, 51);
        report.Observe({ 1 }, 8);
        Expect("buttons: bounded and keeps worst overflow", report.count == report.capacity &&
               report.overflow == 2 && report.overflowPeak.view == 9 && report.overflowPeak.Outside() == 0 &&
               up.view == 7 ? "yes" : "no", "yes");
        report = {};
        Expect("buttons: interval reset", N(report.count + report.overflow + report.overflowPeak.view), "0");
    }
    {
        std::vector<QMsg> q;
        for (int i = 0; i < 3; ++i) QPush(q, WM_MOUSEMOVE, M);
        Expect("queue: three moves of the mouse are one", N(q.size()), "1");
        QPush(q, WM_LBUTTONDOWN, M);
        QPush(q, WM_MOUSEMOVE, M);
        QPush(q, WM_MOUSEMOVE, M);
        Expect("queue: a press keeps the moves on either side of it", N(q.size()), "3");
        QPush(q, WM_MOUSEMOVE, H0);
        Expect("queue: a hand's move never replaces the mouse's", N(q.size()), "4");
    }
    {
        // A page stuck in a script for 30 s while UI mode is on, the game at 144 fps and the mouse moving every frame.
        std::vector<QMsg> q;
        for (int i = 0; i < 30 * 144; ++i) QPush(q, WM_MOUSEMOVE, M);
        Expect("queue: 30 s of mouse moves during one page frame", N(q.size()), "1");
    }
    {
        // A stalled page frame's queue already full of typed keys, then the exit: Escape leaves UI mode, focus goes.
        std::vector<QMsg> q;
        for (std::size_t i = 0; i < In::kQueueSoftCap; ++i) QPush(q, i % 2 ? WM_KEYUP : WM_KEYDOWN, M);
        QPush(q, WM_KEYDOWN, M);
        QPush(q, WM_LBUTTONDOWN, M);
        Expect("queue: past the soft cap a press is dropped", N(q.size()), N(In::kQueueSoftCap));
        QPush(q, WM_LBUTTONUP, M);
        QPush(q, WM_RBUTTONUP, M);
        QPush(q, WM_MBUTTONUP, M);
        QPush(q, WM_XBUTTONUP, M);
        QPush(q, WM_KEYUP, M);
        QPush(q, WM_SYSKEYUP, M);
        QPush(q, 0, M, true);         // the unfocus marker SetUIMode queues
        QPush(q, WM_APP, M, true);    // the release the window's lost focus queues
        Expect("queue: past it every release and both markers still go in", N(q.size()), N(In::kQueueSoftCap + 8));
        QPush(q, WM_MOUSEMOVE, M);
        QPush(q, WM_MOUSEWHEEL, M);
        Expect("queue: past it a new move and the wheel are dropped", N(q.size()), N(In::kQueueSoftCap + 8));
    }
    {
        std::vector<QMsg> q(In::kQueueHardCap, QMsg{ WM_KEYUP, M });
        QPush(q, WM_LBUTTONUP, M);
        QPush(q, 0, M, true);
        Expect("queue: nothing goes in past the hard cap", N(q.size()), N(In::kQueueHardCap));
    }
}

static void MouseTest()
{
    std::printf("== mouse  (GetDoubleClickTime %u ms, SM_CXDOUBLECLK %d)\n", GetDoubleClickTime(), GetSystemMetrics(SM_CXDOUBLECLK));
    using M = MouseEvent;
    Mouse(M::kType_MouseMoved, 60, 320);
    MClear();
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
    for (int i = 1; i <= 3; ++i) Mouse(M::kType_MouseMoved, 60 + 20 * i, 320);
    Mouse(M::kType_MouseUp, 120, 320, M::kButton_Left);
    MDump("drag, moves kButton_None:");
    MClear();
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Right);
    Mouse(M::kType_MouseMoved, 70, 320);
    Mouse(M::kType_MouseUp, 70, 320, M::kButton_Right);
    Mouse(M::kType_MouseUp, 70, 320, M::kButton_Left);
    MDump("left held + right chord:");
    Wait(800);
    MClear();
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Right);
    Mouse(M::kType_MouseUp, 60, 320, M::kButton_Right);
    MDump("right click:");
    const int gaps[] = { 50, 250, 450, 600 };
    for (int g : gaps) {
        Wait(900);
        MClear();
        Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
        Mouse(M::kType_MouseUp, 60, 320, M::kButton_Left);
        Wait(g);
        Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
        Mouse(M::kType_MouseUp, 60, 320, M::kButton_Left);
        Pump();
        std::printf("  two clicks %3d ms apart: %s\n", g, Js("L.filter(function(o){return o.t=='click'||o.t=='dblclick'}).map(function(o){return o.t+o.d}).join(' ')").c_str());
    }
    // A lost release: the button stays down for the page until its next press.
    Wait(900);
    Js("getSelection().removeAllRanges();L.length=0;");
    Mouse(M::kType_MouseMoved, 355, 310);
    Mouse(M::kType_MouseDown, 355, 310, M::kButton_Left);
    Mouse(M::kType_MouseMoved, 450, 310);
    Wait(300);
    MClear();
    Mouse(M::kType_MouseMoved, 600, 330);
    Pump();
    std::printf("  lost-up: later plain move -> %s\n", Js("M()").c_str());
    MClear();
    Mouse(M::kType_MouseDown, 60, 320, M::kButton_Left);
    Mouse(M::kType_MouseUp, 60, 320, M::kButton_Left);
    MDump("lost-up: next click elsewhere:");
}

static void Wheel(int dy, int x = -1, int y = -1)
{
    ScrollEvent e{ ScrollEvent::kType_ScrollByPixel, 0, dy };
    e.x = x; e.y = y;
    g_v->FireScrollEvent(e);
    Pump(2);
}
static void WDump(const char* what) { Pump(); std::printf("  %-52s %-44s %s\n", what, Js("ST()").c_str(), Js("M()").c_str()); }
static void WReset() { Js("['outer','inner','other'].forEach(function(i){document.getElementById(i).scrollTop=0});document.scrollingElement.scrollTop=0;L.length=0;"); Pump(); }

static void WheelTest()
{
    std::printf("== wheel  (#inner at 10..260 x 110..210, #other at 350..650 x 50..250, focus in #other's input)\n");
    NewView();
    Js("document.getElementById('t2').focus()"); WReset();
    Wheel(-40);
    WDump("fresh view, no move, x/y unset:");
    WReset();
    Wheel(-40, 100, 150);
    WDump("fresh view, no move, x/y over #inner:");
    Expect("wheel: x/y over #inner on a view with no move scrolls it", Js("String(document.getElementById('inner').scrollTop>0)"), "true");
    WReset();
    MouseEvent mv{ MouseEvent::kType_MouseMoved, 500, 150, MouseEvent::kButton_None };
    g_v->FireMouseEvent(mv); Pump(); WReset();
    Wheel(-40, 100, 150);
    WDump("after a move over #other, x/y over #inner:");
    WReset();
    Wheel(-40);
    WDump("then x/y unset again (did x/y move the pointer?):");
    WReset();
    Wheel(-40, 2000, 150);
    WDump("x beyond the view width:");
}

// One UI-mode session of Input::LostKeys: each poll 20 ms after the last, what went out as "<scan><d|u|r>" (r = a
// repeat).
struct LostKeysRun {
    In::LostKeys keys;
    std::uint64_t now = 1000, window = 7, repeats = 3;
    bool refuse = false;
    std::string sent;
    LostKeysRun() { Begin(); }
    void Begin() { keys.Begin(window, repeats, In::RepeatTiming::From(1, 31)); }   // 500 ms, then 30 a second
    int Count(char what) const { return static_cast<int>(std::count(sent.begin(), sent.end(), what)); }
    void Key(std::uint8_t k, bool down) { keys.Note(k, down, now); }
    void Polls(int n)
    {
        for (int i = 0; i < n; ++i) {
            now += 20;
            keys.Poll(window, repeats, now, [&](std::uint8_t k, bool down, bool repeat) {
                if (refuse) return false;
                char b[16];
                std::snprintf(b, sizeof(b), "%s%02X%c", sent.empty() ? "" : " ", k, !down ? 'u' : repeat ? 'r' : 'd');
                sent += b;
                return true;
            });
        }
    }
};

static void LostKeysTest()
{
    std::printf("== lost keys: In::LostKeys\n");
    {
        LostKeysRun r;
        r.Key(0x01, true);
        r.Polls(2);
        Expect("a key the window has not had yet waits", r.sent, "");
        r.Polls(1);
        Expect("three polls and 60 ms: passed on", r.sent, "01d");
        r.Key(0x01, false);
        r.Polls(3);
        Expect("its release follows", r.sent, "01d 01u");
        Expect("one press counted", std::to_string(r.keys.Passed()), "1");
    }
    {
        LostKeysRun r;
        r.Key(0x40, true);
        r.Polls(1);
        ++r.window;
        r.Polls(5);
        Expect("the window got it in time: nothing passed on", r.sent, "");
        r.Key(0x01, true);
        r.Polls(5);
        Expect("and nothing for the rest of the session", r.sent, "");
        Expect("the window hears keys", r.keys.WindowHeard() ? "yes" : "no", "yes");
    }
    {
        LostKeysRun r;
        r.Key(0x1E, true);
        for (int i = 1; i <= 3; ++i)
            r.keys.Poll(r.window, r.repeats, r.now + i, [](std::uint8_t, bool, bool) { return true; });
        r.Polls(1);
        r.Polls(1);
        Expect("many polls in one instant still wait for 60 ms", r.sent, "");
        r.Polls(1);
        Expect("then it goes", r.sent, "1Ed");
    }
    {
        LostKeysRun r;
        r.Key(0x1E, true);
        r.Polls(3);
        ++r.window;
        r.Polls(1);
        Expect("the window starts hearing keys: the owed release goes out", r.sent, "1Ed 1Eu");
        r.Key(0x1E, false);
        r.Polls(4);
        Expect("and no second one", r.sent, "1Ed 1Eu");
    }
    {
        LostKeysRun r;
        r.Key(0x40, false);
        r.Polls(4);
        Expect("the release of the key that opened the page stays", r.sent, "");
    }
    {
        LostKeysRun r;
        r.Key(0x38, true);
        r.Key(0x0F, true);
        r.Polls(4);
        r.Key(0x0F, false);
        r.Key(0x38, false);
        r.Polls(4);
        Expect("Alt+Tab stays with the system", r.sent, "");
        r.Key(0xDB, true);
        r.Key(0x20, true);
        r.Key(0xDB, false);
        r.Key(0x20, false);
        r.Polls(4);
        Expect("so does Win+D", r.sent, "");
        r.Key(0xB7, true);
        r.Key(0xB7, false);
        r.Polls(4);
        Expect("and Print Screen", r.sent, "");
        r.Key(0x20, true);
        r.Polls(3);
        Expect("a plain key after them goes", r.sent, "20d");
    }
    {
        LostKeysRun r;
        r.Key(0xB8, true);
        r.Key(0x10, true);
        r.Key(0x0F, true);
        r.Key(0x3E, true);
        r.Polls(3);
        Expect("right Alt goes through for AltGr, without Alt's system keys", r.sent, "B8d 10d");
        r.Key(0x0F, false);
        r.Polls(3);
        Expect("and a key held back gets no release", r.sent, "B8d 10d");
    }
    {
        using In::NotePassedKey;
        const auto l = [](unsigned scan, bool extended) {
            return static_cast<LPARAM>((scan << 16) | (extended ? 1u << 24 : 0u));
        };
        auto bits = NotePassedKey(0, VK_SHIFT, l(0x36, false), true);
        Expect("right Shift down", std::to_string(bits), std::to_string(In::kKbRShift));
        bits = NotePassedKey(bits, VK_SHIFT, l(0x36, false), false);
        bits = NotePassedKey(bits, VK_CONTROL, l(0x1D, true), true);
        Expect("right Ctrl down, Shift up", std::to_string(bits), std::to_string(In::kKbRCtrl));
        bits = NotePassedKey(0, VK_CAPITAL, l(0x3A, false), true);
        bits = NotePassedKey(bits, VK_CAPITAL, l(0x3A, false), false);
        Expect("Caps Lock flips on the press only", std::to_string(bits), std::to_string(In::kKbCaps));
        Expect("a letter changes nothing", std::to_string(NotePassedKey(bits, 'A', l(0x1E, false), true)),
               std::to_string(In::kKbCaps));
    }
    {
        LostKeysRun r;
        r.refuse = true;
        r.Key(0x01, true);
        r.Polls(3);
        r.refuse = false;
        r.Key(0x01, false);
        r.Polls(3);
        Expect("a press that did not go gets no release", r.sent, "");
        Expect("and is not counted", std::to_string(r.keys.Passed()), "0");
    }
    {
        LostKeysRun r;
        r.Key(0x02, true); r.Key(0x02, false); r.Key(0x03, true); r.Key(0x03, false);
        r.Polls(3);
        Expect("a quick run keeps its order", r.sent, "02d 02u 03d 03u");
        r.Begin();
        r.Key(0x04, true);
        r.Polls(3);
        Expect("a new session starts clean", r.sent, "02d 02u 03d 03u 04d");
    }
    {
        LostKeysRun r;
        for (int i = 0; i < 40; ++i) r.Key(static_cast<std::uint8_t>(0x10 + ((i / 2) & 7)), (i & 1) == 0);
        r.Polls(3);
        Expect("a burst past the queue's cap is cut, never wrapped", std::to_string(std::count(r.sent.begin(), r.sent.end(), ' ') + 1),
               std::to_string(In::LostKeys::kCap));
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(27);   // 540 ms held
        Expect("a held key waits for Windows' delay and the wait again", r.sent, "0Ed");
        r.Polls(1);    // 560 ms
        Expect("then it repeats", r.sent, "0Ed 0Er");
        r.Polls(50);   // a second more: 30 a second
        Expect("at the player's rate", std::to_string(r.Count('r')), "31");
        Expect("the press is counted once", std::to_string(r.keys.Passed()), "1");
        r.Key(0x0E, false);
        r.Polls(10);
        Expect("its release ends it at once", std::to_string(r.Count('r')), "31");
        Expect("and goes out", std::to_string(r.Count('u')), "1");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(5);
        r.now += 5000;
        r.Polls(1);
        Expect("a stall brings one repeat, never a burst", std::to_string(r.Count('r')), "1");
        r.Key(0x0E, false);
        r.now += 5000;
        r.Polls(5);
        Expect("and a release in a stall brings none", std::to_string(r.Count('r')), "1");
    }
    {
        LostKeysRun r;
        r.Key(0x1E, true);
        r.Polls(35);
        const int before = r.Count('r');
        r.Key(0x30, true);
        r.Polls(5);
        Expect("another press ends the first key's repeat", std::to_string(r.Count('r')), std::to_string(before));
        r.sent.clear();
        r.Polls(30);
        Expect("and only the newer key repeats", r.sent.substr(0, 3), "30r");
        Expect("never the older", std::to_string(r.sent.find("1Er") == std::string::npos), "1");
        r.Key(0x30, false);
        r.Polls(4);
        r.sent.clear();
        r.Polls(60);
        Expect("the older one does not start again", r.sent, "");
    }
    {
        LostKeysRun r;
        r.Key(0x1D, true);
        r.Polls(5);
        r.Key(0x0E, true);
        r.Polls(28);
        Expect("Ctrl held under a key lets it repeat", r.sent, "1Dd 0Ed 0Er");
        r.Key(0x1D, false);
        r.sent.clear();
        r.Polls(30);
        Expect("and after its release", std::to_string(r.Count('r') > 10), "1");
    }
    for (const int k : { 0x01, 0x1D, 0x9D, 0x2A, 0x36, 0xB8, 0x3A, 0x45, 0x46 }) {
        LostKeysRun r;
        r.Key(static_cast<std::uint8_t>(k), true);
        r.Polls(80);
        char what[64];
        std::snprintf(what, sizeof(what), "key %02X goes out once and does not repeat", k);
        Expect(what, std::to_string(r.Count('d')) + " " + std::to_string(r.Count('r')), "1 0");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(35);
        r.sent.clear();
        r.Key(0x38, true);
        r.Polls(40);
        Expect("left Alt, which stays with the system, ends the repeat too", r.sent, "");
    }
    {
        LostKeysRun r;
        r.Key(0x2D, true);
        r.Key(0x2D, false);
        r.Key(0xDB, true);
        r.Key(0x2D, true);
        r.Polls(60);
        Expect("a key held with Win does not repeat for the tap before it", r.sent, "2Dd 2Du");
    }
    {
        LostKeysRun r;
        for (int i = 0; i < 32; ++i) r.Key(0x0E, (i & 1) == 0);
        r.Key(0x0E, true);
        r.Polls(60);
        Expect("nor one whose press the full queue dropped", std::to_string(r.Count('r')), "0");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(5);
        ++r.repeats;
        r.Polls(60);
        Expect("the window repeats the key itself: no second repeat", r.sent, "0Ed");
        r.Key(0x0E, false);
        r.Polls(4);
        r.Key(0x0E, true);
        r.Polls(30);
        Expect("the next press it does not repeat has ours", std::to_string(r.Count('r') > 0), "1");
        ++r.window;
        r.Polls(1);
        r.sent.clear();
        r.Polls(60);
        Expect("a press through the window ends every repeat", r.sent, "");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(35);
        r.keys.StopRepeat();
        r.sent.clear();
        r.Polls(60);
        Expect("the device lost events: no repeat that nothing could end", r.sent, "");
        r.Key(0x0E, true);
        r.Polls(35);
        Expect("until the next press", std::to_string(r.Count('r') > 0), "1");
        r.refuse = true;
        r.Polls(5);
        r.refuse = false;
        r.sent.clear();
        r.Polls(60);
        Expect("a repeat that did not go (the window is not in front) is the last", r.sent, "");
    }
    {
        LostKeysRun r;
        r.refuse = true;
        r.Key(0x0E, true);
        r.Polls(5);
        r.refuse = false;
        r.Polls(60);
        Expect("a press that did not go does not repeat", r.sent, "");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Key(0x0E, false);
        r.Polls(60);
        Expect("a tap released before it went out does not repeat", r.sent, "0Ed 0Eu");
    }
    {
        LostKeysRun r;
        r.Key(0x0E, true);
        r.Polls(10);
        r.Begin();
        r.sent.clear();
        r.Polls(60);
        Expect("a key held into a new session does not repeat there", r.sent, "");
    }
    {
        const auto slow = In::RepeatTiming::From(3, 0), odd = In::RepeatTiming::From(9, 99);
        Expect("Windows' longest delay", std::to_string(slow.Due(0.99f)) + std::to_string(slow.Due(1.0f)), "01");
        Expect("and slowest rate", std::to_string(slow.Due(2.0f)), "3");
        Expect("values past Windows' range are clamped", std::to_string(odd.Due(2.0f)), "31");
    }
}

// Input::KeyMessages over a registration DirectInput keeps: flags 0x230 exclusive, 0x200 with the messages on. Each step
// as "<result> <flags> <taken> <sets>"; a give-back's result is Nothing 0, Given 1, Theirs 2, Retry 3.
static void KeyMessagesTest()
{
    struct Run {
        using KM = In::KeyMessages;
        KM keys;
        RAWINPUTDEVICE reg{ 1, 6, 0x230, reinterpret_cast<HWND>(1) };
        KM::Read read = KM::Read::Found;
        bool refuse = false;
        int sets = 0;
        KM::Read Get(RAWINPUTDEVICE& d) const { if (read == KM::Read::Found) d = reg; return read; }
        bool Set(const RAWINPUTDEVICE& d) { if (refuse) return false; reg = d; ++sets; return true; }
        std::string Take()
        {
            return Now(keys.Take([&](RAWINPUTDEVICE& d) { return Get(d); }, [&](const RAWINPUTDEVICE& d) { return Set(d); }));
        }
        std::string GiveBack()
        {
            return Now(static_cast<int>(keys.GiveBack([&](RAWINPUTDEVICE& d) { return Get(d); },
                                                      [&](const RAWINPUTDEVICE& d) { return Set(d); })));
        }
        std::string Now(int r) const
        {
            char b[48];
            std::snprintf(b, sizeof(b), "%d %lx %d %d", r, reg.dwFlags, keys.Taken(), sets);
            return b;
        }
    };
    {
        Run r;
        Expect("nothing to give back before it took anything", r.GiveBack(), "0 230 0 0");
        Expect("an exclusive keyboard loses NOLEGACY alone", r.Take(), "1 200 1 1");
        Expect("asking again changes nothing", r.Take(), "0 200 1 1");
        Expect("and gets it back", r.GiveBack(), "1 230 0 2");
        Expect("once", r.GiveBack(), "0 230 0 2");
        Expect("the next page takes it again", r.Take(), "1 200 1 3");
        r.reg.dwFlags = 0x230;
        Expect("DirectInput reacquired (alt-tab): its registration stays", r.GiveBack(), "2 230 0 3");
    }
    {
        Run r;
        r.Take();
        r.reg.dwFlags = 0x230;
        Expect("reacquired under a page: taken again", r.Take(), "1 200 1 2");
        Expect("with what it was to go back to", r.GiveBack(), "1 230 0 3");
    }
    {
        Run r;
        r.Take();
        r.read = Run::KM::Read::None;
        Expect("unacquired under a page (alt-tab): nothing to take", r.Take(), "0 200 1 1");
        Expect("and nothing is registered for it", r.GiveBack(), "0 200 0 1");
    }
    {
        Run r;
        r.Take();
        r.read = Run::KM::Read::None;
        r.Take();
        r.read = Run::KM::Read::Found;
        r.reg.dwFlags = 0x230;
        Expect("reacquired after such a page: the window's keys are over", r.GiveBack(), "2 230 0 1");
    }
    {
        Run r;
        r.Take();
        r.read = Run::KM::Read::Failed;
        Expect("a failed read is tried again", r.GiveBack(), "3 200 1 1");
        r.read = Run::KM::Read::Found;
        r.refuse = true;
        Expect("and so is a refused change", r.GiveBack(), "3 200 1 1");
        r.refuse = false;
        Expect("until it goes", r.GiveBack(), "1 230 0 2");
    }
    {
        Run r;
        r.Take();
        r.reg.dwFlags = 0x230;
        r.refuse = true;
        Expect("a refused second take keeps the first to settle", r.Take(), "0 230 1 1");
        Expect("which is DirectInput's by then", r.GiveBack(), "2 230 0 1");
    }
    {
        Run r;
        r.Take();
        r.reg.hwndTarget = reinterpret_cast<HWND>(2);
        Expect("another component's registration is left alone", r.GiveBack(), "0 200 0 1");
    }
    {
        Run r;
        r.reg.dwFlags = 0x100;
        Expect("a shared keyboard is left alone", r.Take(), "0 100 0 0");
        r.reg.dwFlags = RIDEV_PAGEONLY;
        Expect("RIDEV_PAGEONLY is not NOLEGACY", r.Take(), "0 20 0 0");
        r.reg.dwFlags = 0x230 | RIDEV_APPKEYS;
        Expect("APPKEYS, which needs NOLEGACY, goes with it", r.Take(), "1 200 1 1");
        Expect("and comes back", r.GiveBack(), "1 630 0 2");
        r.refuse = true;
        Expect("a refused change is not taken", r.Take(), "0 630 0 2");
    }
}

// ── hittest: the page function behind content hit testing ────────────────
// A 700x500 page: a wrapper over the whole window that opts out of the pointer, and in it a panel that opts back in
// (with a child), a box that does not, a transparent handle that does, and an iframe.
static const char* kHitPage = R"(<!DOCTYPE html><html><head><style>
html,body{margin:0;height:100%;background:transparent}
#screen{position:fixed;top:0;right:0;bottom:0;left:0;pointer-events:none}
#panel{position:absolute;left:100px;top:100px;width:200px;height:100px;background:#333;pointer-events:auto}
#child{margin:10px;width:50px;height:20px;background:#666}
#inert{position:absolute;left:400px;top:100px;width:100px;height:100px;background:#933}
#handle{position:absolute;left:400px;top:300px;width:100px;height:40px;pointer-events:auto}
#frame{position:absolute;left:100px;top:300px;width:120px;height:80px;border:0;pointer-events:auto}
</style></head><body><div id="screen"><div id="panel"><div id="child"></div></div><div id="inert"></div>
<div id="handle"></div><iframe id="frame" srcdoc="<html><body style='background:transparent'></body></html>"></iframe>
</div></body></html>)";

static std::string Hit(int x, int y) { return Js(HT::CallScript(x, y)); }

static void HitTestTest()
{
    std::printf("== hittest: HitTest::kPageScript\n");
    NewView(kHitPage, "file:///hit.html", HT::kPageScript);
    Expect("hittest: on the panel", Hit(150, 180), "1");
    Expect("hittest: on the panel's child", Hit(120, 115), "1");
    Expect("hittest: on the wrapper beside the panel (pointer-events none)", Hit(350, 50), "0");
    Expect("hittest: on a box that inherits pointer-events none", Hit(450, 150), "0");
    Expect("hittest: on a transparent element that takes the pointer", Hit(450, 320), "1");
    Expect("hittest: on an iframe with nothing in it", Hit(160, 340), "1");
    Expect("hittest: left of the page", Hit(-5, -5), "0");
    Expect("hittest: past the page's edge", Hit(5000, 5000), "0");
    Expect("hittest: the answers the host reads as empty", std::string(HT::Empty(Hit(350, 50)) ? "empty" : "element") + " " +
           (HT::Empty(Hit(150, 180)) ? "empty" : "element"), "empty element");
    // The wrapper taking the pointer again covers everything.
    Js("document.getElementById('screen').style.pointerEvents='auto'"); Pump();
    Expect("hittest: a wrapper that takes the pointer covers the page", Hit(350, 50), "1");
    Js("document.getElementById('screen').style.pointerEvents=''"); Pump();
    // A page that replaces the lookup or the function changes nothing.
    Js("document.elementFromPoint=function(){return document.getElementById('panel');};"
       "Document.prototype.elementFromPoint=function(){return document.getElementById('panel');};");
    Expect("hittest: a page's own elementFromPoint is not asked", Hit(350, 50), "0");
    Js("try{window.__mlHit=function(){return '0';};}catch(e){}");
    Expect("hittest: a page cannot replace the function", Hit(150, 180), "1");
    // <body> filling the window is not an element; a div in it is.
    NewView("<!DOCTYPE html><html><body style='margin:0;height:100%;background:#123'><div id='d' style='width:50px;height:50px'></div></body></html>",
            "file:///hit2.html", HT::kPageScript);
    Expect("hittest: <body>, even painted", Hit(300, 300), "0");
    Expect("hittest: a div in it", Hit(20, 20), "1");
    // A document still loading (here one the page opened and has not closed) takes the pointer everywhere.
    Js("document.open();document.write('<body style=\"margin:0\"><div style=\"width:50px;height:50px\"></div>');");
    Expect("hittest: a document still loading takes the pointer", Js("document.readyState") + " " + Hit(300, 300), "loading 1");
    Js("document.close();"); Pump();
    Expect("hittest: once it has loaded, its <body> does not", Hit(300, 300), "0");
    Expect("hittest: once it has loaded, its div does", Hit(20, 20), "1");
    // A page the page core never reached answers as an element.
    NewView("<!DOCTYPE html><html><body></body></html>", "file:///hit3.html", nullptr);
    Expect("hittest: a page without the function takes the pointer", Hit(300, 300), "1");
}

static int ToolMain(int argc, char** argv)
{
    if (argc < 2) { std::printf("usage: inputprobe <sdkDir> [paths|polled|polledcontrol|release|leave|guard|routes|queue|hittest|lostkeys|keymessages|keys|dead|state|mouse|wheel|contextmenu|menufault|armfault ...]\n"); return 2; }
    const std::string sdk = argv[1];
    std::vector<std::string> want;
    for (int i = 2; i < argc; ++i) want.push_back(argv[i]);
    auto on = [&](const char* s) {
        if (want.empty()) return std::string(s) != "polledcontrol" && std::string(s) != "menufault" && std::string(s) != "armfault";
        return std::find(want.begin(), want.end(), std::string(s)) != want.end();
    };
    Config cfg;
    Platform::instance().set_config(cfg);
    Platform::instance().set_font_loader(GetPlatformFontLoader());
    Platform::instance().set_file_system(GetPlatformFileSystem(String(sdk.c_str())));
    g_r = Renderer::Create();
    NewView();
    if (on("paths")) PathsTest();
#ifndef MG_NO_MINHOOK
    if (on("polled")) PolledTest(false);
    if (on("polledcontrol")) PolledTest(true);
#else
    if (on("polled") || on("polledcontrol")) std::printf("== polled keys: skipped (built without MinHook)\n");
#endif
    if (on("release")) { NewView(); ReleaseTest(); }
    if (on("leave")) { NewView(); LeaveTest(); }
    if (on("guard")) GuardTest();
    if (on("routes")) RoutesTest();
    if (on("queue")) QueueTest();
    if (on("hittest")) HitTestTest();
    if (on("lostkeys")) LostKeysTest();
    if (on("keymessages")) KeyMessagesTest();
    if (on("keys")) { NewView(); KeysTest(); }
    if (on("dead")) { NewView(); DeadTest(); }
    if (on("state")) { NewView(); StateTest(); }
    if (on("mouse")) { NewView(); MouseTest(); }
    if (on("wheel")) WheelTest();
    // Last: a fault ends the run, which must not hide another section's results.
    if (on("contextmenu")) ContextMenuTest(MenuRun::Guard);
    if (on("menufault")) ContextMenuTest(MenuRun::NoGuard);
    if (on("armfault")) ContextMenuTest(MenuRun::NoArm);
    if (g_made) {
        std::printf("== MakeKeyEvent over the run (%d events)\n", g_made);
        Expect("the bits reached the constructor every time", std::to_string(g_notApplied) + " misses", "0 misses");
        Expect("the thread's keyboard state put back every time", std::to_string(g_notRestored) + " misses", "0 misses");
    }
    g_v = nullptr;
    g_r = nullptr;
    std::printf("\n%d check(s) failed\n", g_fails);
    return g_fails;
}

// MG_PAGE_FIBER=1: on the page fiber, as Magelight runs pages (../fiber-gc-test/FiberRun.h).
int main(int argc, char** argv) { return FiberRun::Run(argc, argv, &ToolMain); }
