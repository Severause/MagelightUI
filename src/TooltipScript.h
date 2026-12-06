#pragma once
// The page core's tooltip (TooltipCore.h has the host's half). Installed after window.magelight by a host that
// sends '__tooltip' (PageCoreScript.h, Desc::tooltips), and idle until the first message.
//
// The page draws the title the host hands it on '__tooltip' ({t, c}: the text, the
// cursor's height in CSS px; {l:1} = the pointer left the page, so nothing shows until it moves here
// again). 400 ms on a title, below the cursor, kept on screen; a click, a key or the wheel hides it and the
// same title stays hidden until it changes; a scroll hides it until the pointer moves. Opt out with
// data-ml-tooltip=off on an element (or <html>), or by cancelling the 'magelight:tooltip' event; the
// --ml-tooltip-bg/-fg/-border/-font properties style it.

namespace Magelight::Tooltip {

    inline constexpr const char* kPageScript =
        "(function(){if(!window.magelight)return;var tip=null,text='',shown=false,timer=0,x=0,y=0,c=24,over=null,muted=null,away=false;"
        "function off(e){while(e&&e.getAttribute){if(e.getAttribute('data-ml-tooltip')==='off')return true;e=e.parentNode;}return false;}"
        "function el(){if(tip)return tip;tip=document.createElement('div');tip.id='__ml_tip';tip.setAttribute('aria-hidden','true');"
        "var s=tip.style;s.position='fixed';s.left='0';s.top='0';s.zIndex='2147483646';s.pointerEvents='none';s.display='none';"
        "s.whiteSpace='pre-line';s.boxSizing='border-box';s.padding='4px 8px';s.borderRadius='3px';"
        "s.background='var(--ml-tooltip-bg,#1e1e20)';s.color='var(--ml-tooltip-fg,#f0f0f0)';"
        "s.border='1px solid var(--ml-tooltip-border,#5c5c60)';s.font='var(--ml-tooltip-font,12px/1.35 sans-serif)';"
        "s.boxShadow='0 2px 8px rgba(0,0,0,0.45)';document.documentElement.appendChild(tip);return tip;}"
        "function hide(){clearTimeout(timer);timer=0;if(shown&&tip)tip.style.display='none';shown=false;}"
        "function place(){var t=tip;t.style.left='0';t.style.top='0';var w=window.innerWidth,h=window.innerHeight,r=t.getBoundingClientRect(),l=x+2,o=y+c+4;"
        "if(l+r.width>w-4)l=Math.max(4,w-4-r.width);if(o+r.height>h-4)o=Math.max(4,y-4-r.height);"
        "t.style.left=Math.round(l)+'px';t.style.top=Math.round(o)+'px';}"
        "function show(){timer=0;if(!text||text===muted||away)return;var go=!off(over);"
        "if(go)try{go=window.dispatchEvent(new CustomEvent('magelight:tooltip',{cancelable:true,detail:{text:text,target:over}}));}catch(e){}"
        "if(!go){hide();muted=text;return;}"
        "var t=el();t.style.maxWidth=Math.max(160,Math.round(window.innerWidth*0.4))+'px';t.textContent=text;"
        "t.style.display='block';shown=true;place();}"
        "function arm(){clearTimeout(timer);timer=setTimeout(show,400);}"
        "function quiet(){if(text)muted=text;hide();}"
        "window.magelight.on('__tooltip',function(a){var m;try{m=JSON.parse(a);}catch(e){return;}"
        "if(m.l){away=true;hide();return;}if(typeof m.c==='number')c=m.c;var t=typeof m.t==='string'?m.t:'';"
        "if(t!==muted)muted=null;if(t===text&&(shown||timer))return;text=t;if(!t){hide();return;}if(shown)show();else arm();});"
        "document.addEventListener('mousemove',function(ev){x=ev.clientX;y=ev.clientY;away=false;if(text&&!shown&&!timer&&text!==muted)arm();},true);"
        "document.addEventListener('mouseover',function(ev){over=ev.target;},true);"
        "document.addEventListener('mousedown',quiet,true);document.addEventListener('keydown',quiet,true);"
        "document.addEventListener('wheel',quiet,true);document.addEventListener('scroll',hide,true);"
        "})();";
}
