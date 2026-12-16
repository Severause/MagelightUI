#pragma once
// The page core: the script every host installs in a page's fresh window object, before the page's own scripts run.
// It gives the page window.__MAGELIGHT__ (which view it is, what the host can do) and window.magelight (send / on /
// off / pending, with messages buffered until the page subscribes), then the parts whose host half the host has:
// sounds, hit testing, the IME box, tooltips, the gamepad helper and the accessibility reader. One text for every
// host, so a page behaves the same in each game; a host leaves out a part only when it lacks that part's host
// half. Engine-free but for InputCore.h (windows.h and Ultralight's KeyEvent.h, as that header says);
// tools/pagecore-test checks what Build puts in and leaves out.
//
// A message from the host reaches a page as window[channel](text) when window has a function of that name, else
// through magelight._dispatch. So a channel named after a global function never reaches magelight.on, whoever put
// the function there: the page, a library it loads, or the host itself, whose shim for each JS listener a mod
// registers is window[<listener name>]. One name cannot be both a listener and a channel to the page.

#include "A11yScript.h"
#include "GamepadScript.h"
#include "HitTestCore.h"
#include "ImeScript.h"
#include "InputCore.h"
#include "TooltipScript.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Magelight::PageCore {

    // The largest '__files' request the page core sends, in UTF-8 bytes: the host drops a longer one unanswered
    // (ReadFolders::kMaxRequestBytes, which MagelightFiles.cpp checks is the same).
    inline constexpr std::size_t kFilesMaxInFlight = 16;
    inline constexpr std::size_t kFilesMaxRequestBytes = 2048;

    // The accessibility reader: left out, installed idle (it starts on '__a11y' "on"), or installed started.
    enum class A11yStart { Absent, Idle, Started };

    struct Desc {
        // window.__MAGELIGHT__. `viewId` is the id as decimal text: the page core's calls to __mlNative carry it as a
        // string. `identity` is the members between viewId and capabilities, no braces ("modId":"X","viewName":"y");
        // `capabilities` a JS object; `runtimeUrl` a quoted JS string.
        std::string_view version;
        std::uint32_t versionNumber = 0;
        std::string_view viewId;
        std::string_view identity;
        std::string_view capabilities = "{}";
        bool dev = false;
        std::string_view runtimeUrl = "''";
        // The parts. Each needs its host half: off, magelight.sound and magelight.hostTheme are still there and do
        // nothing, so a page written for one host runs on another.
        bool sound = false;       // magelight.sound and data-ml-sound / data-ml-sound-hover ('__sound')
        bool hostTheme = false;   // magelight.hostTheme ('__hosttheme')
        bool hitTest = false;     // HitTestCore.h
        bool ime = false;         // ImeScript.h ('__ime')
        bool tooltips = false;    // TooltipScript.h ('__tooltip')
        bool gamepad = false;     // GamepadScript.h ('__gamepad')
        bool files = false;       // magelight.files ('__files', MagelightFiles.h); off, its calls reject 'unavailable'
        A11yStart a11y = A11yStart::Absent;   // A11yScript.h ('__a11y')
    };

    // The script, guarded by window.__mlCore so it runs once per window object. __mlNative(id, channel, text) must
    // exist on the window before it runs.
    inline std::string Build(const Desc& d)
    {
        const std::string id(d.viewId);
        // The host marker first: a page can tell which host it runs on at its first line.
        std::string out =
            "if(!window.__mlCore){Object.defineProperty(window,'__mlCore',{value:true});"
            "window.__MAGELIGHT__={version:'" + std::string(d.version) + "',versionNumber:" +
            std::to_string(d.versionNumber) +
            ",viewId:" + id + "," + std::string(d.identity) +
            ",capabilities:" + std::string(d.capabilities) +
            ",dev:" + (d.dev ? "true" : "false") +
            ",runtimeUrl:" + std::string(d.runtimeUrl) + "};"
            "window.magelight=(function(){var subs=Object.create(null),id='" + id + "';"
            // Only undelivered messages enter this document-wide FIFO. Charge both strings
            // as UTF-16. Keep the subscribed path independent of the size of the backlog.
            R"JS(
var queue=[],units=0,latest=new Set(),warned=false,limit=2097152;
function overflow(){
    if(!warned){warned=true;console.warn('[magelight] replay buffer full, dropping messages');}
}
function take(ch){
    var found=[];
    queue=queue.filter(function(m){
        if(m.ch!==ch)return true;
        units-=m.size;found.push(m.arg);return false;
    });
    return found;
}
function buffer(ch,arg){
    var size=ch.length+arg.length;
    if(size>limit){overflow();return;}
    if(latest.has(ch))take(ch);
    while(queue.length>=256||units+size>limit){
        units-=queue.shift().size;overflow();
    }
    queue.push({ch:ch,arg:arg,size:size});units+=size;
}
function dispatch(ch,arg){var s=subs[ch];if(!s||!s.length){buffer(ch,arg);return;}
)JS"
            "for(var i=0;i<s.length;i++){try{s[i](arg);}catch(e){console.error('[magelight] handler for '+ch+' threw',e);}}}"
            "return{send:function(ch,p){var a=p==null?'':(typeof p==='string'?p:JSON.stringify(p));__mlNative(id,ch,a);},";
        // 0.29.0: magelight.sound('click') -> the reserved '__sound' channel (host plays it through the game's audio)
        out += d.sound ? "sound:function(n){try{__mlNative(id,'__sound',n==null?'':String(n));}catch(e){}},"
                       : "sound:function(){},";
        // 0.31.9: magelight.hostTheme({v:1,keyboard:{..},cursor:{..}}) or (null) -> the reserved '__hosttheme' channel
        out += d.hostTheme ? "hostTheme:function(o){try{__mlNative(id,'__hosttheme',o==null?'':JSON.stringify(o));}catch(e){}},"
                           : "hostTheme:function(){},";
        // 1.12.0: magelight.files, replaced below by the working one when the host has it.
        out += "files:(function(){function no(){var e=new Error('magelight.files is not available here');e.code='unavailable';"
               "return Promise.reject(e);}return{list:no,stat:no,read:no};})(),";
        out +=
            "on:function(ch,fn){(subs[ch]=subs[ch]||[]).push(fn);var b=take(ch);if(b.length){for(var i=0;i<b.length;i++){try{fn(b[i]);}catch(e){console.error('[magelight] replay for '+ch+' threw',e);}}}"
            "return function(){window.magelight.off(ch,fn);};},"
            "off:function(ch,fn){var s=subs[ch];if(!s)return;var i=s.indexOf(fn);if(i>=0)s.splice(i,1);if(!s.length)delete subs[ch];},"
            "replayLatest:function(ch,on){if(on===false){latest.delete(ch);return;}latest.add(ch);"
            "var b=take(ch);if(b.length)buffer(ch,b[b.length-1]);},"
            "_dispatch:dispatch,pending:function(ch){return queue.filter(function(m){return m.ch===ch;}).length;}};})();";
        if (d.sound) {
            // UI sounds (0.29.0): the markup convention. data-ml-sound="click"
            // plays on click (keyboard activation raises click too), data-ml-sound-hover
            // ="focus" on entering the element. Delegated on document so a manifest-only
            // mod gets button sounds from one attribute; 'mouseover' (bubbles) with a
            // last-element latch, since 'mouseenter' does not bubble. The host throttles
            // hover per view.
            out +=
                "(function(){var id='" + id + "',last=null;"
                "function up(e,a){while(e&&e.getAttribute){if(e.hasAttribute(a))return e;e=e.parentNode;}return null;}"
                "document.addEventListener('click',function(ev){var t=up(ev.target,'data-ml-sound');if(!t)return;"
                // A <label> wrapping its control re-dispatches the click on the control: play that one only.
                "if(t.control&&!t.control.disabled&&!t.control.contains(ev.target)&&t.contains(t.control))return;"
                "var n=t.getAttribute('data-ml-sound');if(n)try{__mlNative(id,'__sound',n);}catch(e){}},true);"
                "document.addEventListener('mouseover',function(ev){var t=up(ev.target,'data-ml-sound-hover');if(t===last)return;last=t;if(!t)return;"
                "var n=t.getAttribute('data-ml-sound-hover');if(n)try{__mlNative(id,'__sound','hover:'+n);}catch(e){}},true);"
                "})();";
        }
        if (d.files) {
            // magelight.files (1.12.0): each call is one '__files' request; the host answers every one on '__files'
            // with its q and op. q starts at a random number on every load, so a reply still queued for the page's
            // last load (a reload, a hibernate) matches nothing here and is dropped. A request the host would drop
            // unanswered for its size is refused here instead.
            out +=
                "(function(){var m=window.magelight,id='" + id + "',n=Math.floor(Math.random()*1e9)*1000,wait={},count=0;"
                // Preserve the receiver even when a later page script defines window.__files or replaces _dispatch.
                "Object.defineProperty(window,'__mlFileReply',{value:m._dispatch.bind(m,'__files')});"
                "m.on('__files',function(t){var r;try{r=JSON.parse(t);}catch(e){return;}var w=r&&wait[r.q];"
                "if(!w||w[2]!==r.op)return;delete wait[r.q];--count;"
                "if(r.ok)w[0](r.op==='list'?{entries:r.entries,truncated:!!r.truncated}:r.op==='stat'?r.stat:r.data);"
                "else{var e=new Error(r.message||r.code);e.code=r.code;w[1](e);}});"
                "function ask(op,p,as){return new Promise(function(ok,no){var q=++n,"
                "a=JSON.stringify({q:q,op:op,path:p==null?'':String(p),as:as});"
                "if(new TextEncoder().encode(a).length>" + std::to_string(kFilesMaxRequestBytes) + "){"
                "var e=new Error('the path is too long');e.code='bad-path';no(e);return;}"
                "function busy(){var e=new Error('too many pending file requests');e.code='busy';no(e);}"
                "if(count>=" + std::to_string(kFilesMaxInFlight) + "){busy();return;}"
                "wait[q]=[ok,no,op];++count;try{if(__mlNative(id,'__files',a)===false){delete wait[q];--count;busy();}}"
                "catch(x){delete wait[q];--count;no(x);}});}"
                "m.files={list:function(p){return ask('list',p);},stat:function(p){return ask('stat',p);},"
                "read:function(p,o){return ask('read',p,o&&o.as==='base64'?'base64':'text');}};})();";
        }
        // Middle, back and forward buttons: no autoscroll, auxclick instead of click; no WebKit context menu, in
        // the page or its frames (InputCore.h).
        out += Input::kPointerGuardScript;
        // Content hit testing: the function the host asks whether the page has an element at a point.
        if (d.hitTest) out += HitTest::kPageScript;
        if (d.ime) out += Ime::kPageScript;
        if (d.tooltips) out += Tooltip::kPageScript;
        // window.magelight.gamepad, idle until the host sends '__gamepad'.
        if (d.gamepad) out += Gamepad::kPageScript;
        if (d.a11y != A11yStart::Absent) {
            out += A11y::kPageScript;
            out += d.a11y == A11yStart::Started ? "(1);" : "(0);";
        }
        out += "}";
        return out;
    }
}
