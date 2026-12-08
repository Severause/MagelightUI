// The page core every host installs (src/PageCoreScript.h): what Build puts in for a host that has every part's host
// half (the Skyrim host), what it leaves out for one that has none (MagelightCP), and that each switch adds its own
// part and nothing else. Text only: the parts themselves run in Ultralight's WebKit in tools/ime-box-test,
// tools/gamepad-page-test and tools/a11y-test, and the whole core in cyberpunk/tools/view_test. Exit 0 when every
// check passes.
#include "PageCoreScript.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace PC = Magelight::PageCore;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    bool Has(const std::string& s, const char* text) { return s.find(text) != std::string::npos; }

    std::size_t Count(const std::string& s, const char* text)
    {
        std::size_t n = 0;
        for (std::size_t at = s.find(text); at != std::string::npos; at = s.find(text, at + 1)) ++n;
        return n;
    }

    bool EndsWith(const std::string& s, const char* tail)
    {
        const std::size_t n = std::strlen(tail);
        return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
    }

    PC::Desc Bare()
    {
        PC::Desc d;
        d.version = "0.1.0-test";
        d.versionNumber = 100;
        d.viewId = "26";
        d.identity = "modId:\"Mod\",viewName:\"panel\"";
        return d;
    }

    PC::Desc Full()
    {
        PC::Desc d = Bare();
        d.capabilities = "{\"gpu\":1}";
        d.dev = true;
        d.runtimeUrl = "\"file:///C:/x/\"";
        d.sound = d.hostTheme = d.hitTest = d.ime = d.tooltips = d.gamepad = d.files = true;
        d.a11y = PC::A11yStart::Idle;
        return d;
    }
}

int main()
{
    const std::string bare = PC::Build(Bare());
    const std::string full = PC::Build(Full());
    const char* const guard = "if(!window.__mlCore){Object.defineProperty(window,'__mlCore',{value:true});";
    const char* const pointer = Magelight::Input::kPointerGuardScript;

    // The identity object and window.magelight: every host's.
    Check(bare.rfind(guard, 0) == 0 && full.rfind(guard, 0) == 0, "the core runs once per window object");
    Check(Has(bare, "window.__MAGELIGHT__={version:'0.1.0-test',versionNumber:100,viewId:26,modId:\"Mod\",viewName:\"panel\","
                    "capabilities:{},dev:false,runtimeUrl:''};window.magelight=(function(){"),
          "the identity object carries the host's values, then window.magelight follows");
    Check(Has(full, ",capabilities:{\"gpu\":1},dev:true,runtimeUrl:\"file:///C:/x/\"};"),
          "capabilities, dev and the runtime URL are the host's");
    Check(Has(bare, "id='26';") && Count(bare, "'26'") == 1, "the bare core names its view once, as text");
    for (const char* verb : { "send:function(ch,p)", "on:function(ch,fn)", "off:function(ch,fn)", "pending:function(ch)",
                              "_dispatch:dispatch" })
        Check(Has(bare, verb) && Has(full, verb), (std::string("window.magelight has ") + verb).c_str());
    Check(EndsWith(bare, "}") && EndsWith(full, "(0);}"), "the guard's block is closed last");

    // A host with no part's host half: the verbs are there and do nothing, and no part's script is installed.
    Check(Has(bare, "sound:function(){},hostTheme:function(){},files:(function(){function no(){"),
          "without their host halves sound and hostTheme do nothing, and files rejects");
    Check(Has(bare, "e.code='unavailable';return Promise.reject(e);}return{list:no,stat:no,read:no};})(),"),
          "files' three calls reject with the code 'unavailable'");
    for (const char* channel : { "'__sound'", "'__hosttheme'", "'__ime'", "'__tooltip'", "'__gamepad'", "'__a11y'", "'__files'" })
        Check(!Has(bare, channel) && Has(full, channel), (std::string("only a host with that part names ") + channel).c_str());
    Check(Has(bare, pointer) && EndsWith(bare, (std::string(pointer) + "}").c_str()),
          "the pointer guard is every host's, and the bare core ends with it");

    // Each switch adds its own part.
    const auto with = [](void (*set)(PC::Desc&)) {
        PC::Desc d = Bare();
        set(d);
        return PC::Build(d);
    };
    const auto adds = [&](const std::string& s, const char* part) {
        return s.size() == bare.size() + std::strlen(part) && Has(s, part);
    };
    Check(adds(with([](PC::Desc& d) { d.hitTest = true; }), Magelight::HitTest::kPageScript), "hitTest adds the hit test");
    Check(adds(with([](PC::Desc& d) { d.ime = true; }), Magelight::Ime::kPageScript), "ime adds the IME box");
    Check(adds(with([](PC::Desc& d) { d.tooltips = true; }), Magelight::Tooltip::kPageScript), "tooltips adds the tooltip");
    Check(adds(with([](PC::Desc& d) { d.gamepad = true; }), Magelight::Gamepad::kPageScript), "gamepad adds the helper");
    {
        const std::string idle = with([](PC::Desc& d) { d.a11y = PC::A11yStart::Idle; });
        const std::string started = with([](PC::Desc& d) { d.a11y = PC::A11yStart::Started; });
        const std::size_t reader = std::strlen(Magelight::A11y::kPageScript);
        Check(idle.size() == bare.size() + reader + 4 && EndsWith(idle, "(0);}"), "an idle reader is called with 0");
        Check(started.size() == idle.size() && EndsWith(started, "(1);}"), "a started one with 1");
    }
    {
        const std::string sound = with([](PC::Desc& d) { d.sound = true; });
        Check(Has(sound, "sound:function(n){try{__mlNative(id,'__sound'") && Has(sound, "data-ml-sound-hover") &&
                  Has(sound, "hostTheme:function(){},") && Count(sound, "'26'") == 2,
              "sound adds the verb and the markup convention, under the same view id");
        const std::string theme = with([](PC::Desc& d) { d.hostTheme = true; });
        Check(Has(theme, "hostTheme:function(o){try{__mlNative(id,'__hosttheme'") && Has(theme, "sound:function(){},") &&
                  !Has(theme, "data-ml-sound"),
              "hostTheme adds its verb and nothing of sound's");
        const std::string files = with([](PC::Desc& d) { d.files = true; });
        Check(Has(files, "m.on('__files',") && Has(files, "__mlNative(id,'__files',") && Has(files, "m.files={list:") &&
                  Count(files, "'26'") == 2 && !Has(files, "data-ml-sound"),
              "files adds the working calls under the same view id, and nothing of sound's");
        Check(files.find("m.files={list:") < files.find(Magelight::Input::kPointerGuardScript),
              "files replaces the stub before the other parts are installed");
    }

    // Every part, in the order a later one may rely on: window.magelight first, the reader last.
    {
        const std::size_t ml = full.find("window.magelight=(function(){"), snd = full.find("data-ml-sound-hover"),
                          ptr = full.find(pointer), hit = full.find(Magelight::HitTest::kPageScript),
                          ime = full.find(Magelight::Ime::kPageScript), tip = full.find(Magelight::Tooltip::kPageScript),
                          pad = full.find(Magelight::Gamepad::kPageScript), a11y = full.find(Magelight::A11y::kPageScript);
        Check(a11y != std::string::npos && ml < snd && snd < ptr && ptr < hit && hit < ime && ime < tip && tip < pad && pad < a11y,
              "the full core holds every part, window.magelight first and the reader last");
    }

    std::printf(g_fails ? "\n%d check(s) FAILED\n" : "\nALL PASSED\n", g_fails);
    return g_fails ? 1 : 0;
}
