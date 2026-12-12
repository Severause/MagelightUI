#pragma once
// The page core's IME candidate box (ImeCore.h has the host's rules; tools/ime-box-test runs this in Ultralight's
// WebKit). Installed after window.magelight by a host that sends '__ime' (PageCoreScript.h, Desc::ime), and idle
// until the first message.
//
// It draws the IME's candidate list the host hands it on '__ime', in a box at
// the anchor, the composition character the IME's window would open at, in viewport CSS px (the
// composition itself is the field's own: Editor::SetComposition). Every message is first a cancelable
// 'magelight:ime' window event carrying it whole; a page that draws its own list cancels it, or sets
// data-ml-ime=off on the field, an ancestor, or an iframe on the way to it (<html>: the whole page). The
// --ml-ime-bg/-fg/-border/-font/-selected-bg/-selected-fg/-max-width properties style the box; without
// --ml-ime-font it takes the focused field's font family and rendered size, and without a colour of its own
// the page's --ml-tooltip-* one, else one read from the field (colors).

namespace Magelight::Ime {

    inline constexpr const char* kPageScript =
        "(function(){if(!window.magelight)return;var box=null,edge=null,selBg='#5c5c60',selFg='#ffffff';"
        "function off(e){while(e&&e.getAttribute){if(e.getAttribute('data-ml-ime')==='off')return true;e=e.parentNode;}return false;}"
        // The focused element through same-origin iframes (an editor written into about:blank), and the frames on
        // the way.
        "function deep(){var e=document.activeElement||document.documentElement,fr=[];"
        "for(var i=0;e&&i<16&&(e.tagName||'').toUpperCase()==='IFRAME';i++){var d=null;try{d=e.contentDocument;}catch(x){}"
        "if(!d||!d.activeElement)break;fr.push(e);e=d.activeElement;}return{e:e,frames:fr};}"
        "function offFocus(){var f=deep();if(off(f.e))return true;for(var i=0;i<f.frames.length;i++)if(off(f.frames[i]))return true;return false;}"
        // The CSS zoom an element is drawn at within its document (an iframe's content is drawn 1:1 whatever zoom
        // its frame is under).
        "function zoomOf(e){var z=1;for(;e&&e.nodeType===1;e=e.parentNode){var v=parseFloat(e.ownerDocument.defaultView.getComputedStyle(e).zoom);if(v>0)z*=v;}return z;}"
        // The box's font: --ml-ime-font when the page sets it, else the focused field's family at the size it is
        // drawn at, carried into the box's own px (its zoom over the box's), line-height 1.4; 14px sans-serif with
        // no field. Padding and the default max-width are in em, so they follow it.
        // A custom property the page sets, as seen from the box ('' when unset).
        "function cv(e,n){var r='';try{r=getComputedStyle(e).getPropertyValue(n);}catch(x){}return r&&r.trim()?r.trim():'';}"
        // The focused field (through same-origin iframes), or null when focus is on no element of its own.
        "function field(){var f=deep().e;return f&&f.nodeType===1&&f!==f.ownerDocument.documentElement&&"
        "(f!==f.ownerDocument.body||f.isContentEditable)?f:null;}"
        "function font(b){var s=b.style;if(cv(b,'--ml-ime-font')){s.font='var(--ml-ime-font)';return;}"
        "var f=null,px=14,fam='sans-serif';"
        "try{f=field();if(f){var cs=f.ownerDocument.defaultView.getComputedStyle(f),p=parseFloat(cs.fontSize);"
        "if(p>0){px=p*zoomOf(f)/zoomOf(b);if(cs.fontFamily)fam=cs.fontFamily;}}}catch(x){}"
        "s.font=(Math.round(px*100)/100)+'px/1.4 '+fam;}"
        // Colours, read once per change: rgba() of a computed colour, the WCAG contrast of two.
        "function rgba(s){var m=String(s||'').match(/-?[\\d.]+/g);if(!m||m.length<3)return null;return[+m[0],+m[1],+m[2],m.length>3?+m[3]:1];}"
        "function css(c){return 'rgb('+Math.round(c[0])+','+Math.round(c[1])+','+Math.round(c[2])+')';}"
        "function mix(a,b,t){return[a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t,1];}"
        "function lum(c){function f(x){x/=255;return x<=0.03928?x/12.92:Math.pow((x+0.055)/1.055,2.4);}"
        "return 0.2126*f(c[0])+0.7152*f(c[1])+0.0722*f(c[2]);}"
        "function ratio(a,b){var x=lum(a),y=lum(b);return(Math.max(x,y)+0.05)/(Math.min(x,y)+0.05);}"
        // The gradients of a computed background-image, top layer first ({k: linear|radial|conic, a: its arguments});
        // url() images are not colours and are left out.
        "function grads(s){var out=[],re=/(?:repeating-)?(linear|radial|conic)-gradient\\(/g,m;"
        "while((m=re.exec(s))){var j=re.lastIndex,d=1;for(;j<s.length&&d>0;j++){if(s[j]==='(')d++;else if(s[j]===')')d--;}"
        "out.push({k:m[1],a:s.slice(re.lastIndex,j-1)});re.lastIndex=j;}return out;}"
        // A gradient's colour at the point: along a linear one, the colour at the point's place on its line (t, 0..1
        // from its start); a radial or conic one, its stops averaged by their alpha.
        "function gcol(g,er,pr){var st=[],re=/rgba?\\([^)]*\\)([^,]*)/g,m;while((m=re.exec(g.a))){var c=rgba(m[0]),q=/(-?[\\d.]+)%/.exec(m[1]);"
        "if(c)st.push({c:c,p:q?(+q[1])/100:null});}if(!st.length)return null;"
        "if(g.k!=='linear'){var w=0,r=[0,0,0,0];for(var i=0;i<st.length;i++){var s=st[i].c;w+=s[3];r[0]+=s[0]*s[3];r[1]+=s[1]*s[3];r[2]+=s[2]*s[3];}"
        "return w>0?[r[0]/w,r[1]/w,r[2]/w,w/st.length]:null;}"
        "for(var i=0;i<st.length;i++)if(st[i].p==null)st[i].p=st.length>1?i/(st.length-1):0;"
        "var head=g.a.slice(0,g.a.indexOf('rgb')),deg=180,tm=/to\\s+(top|bottom|left|right)(?:\\s+(top|bottom|left|right))?/.exec(head);"
        "if(tm){var A={top:0,right:90,bottom:180,left:270},x=A[tm[1]];if(tm[2]){var y=A[tm[2]];x=(x===0&&y===270)||(x===270&&y===0)?315:(x+y)/2;}deg=x;}"
        "else{var dm=/(-?[\\d.]+)(deg|turn|rad|grad)/.exec(head);if(dm){var n=+dm[1];deg=dm[2]==='turn'?n*360:dm[2]==='rad'?n*180/Math.PI:dm[2]==='grad'?n*0.9:n;}}"
        "var th=deg*Math.PI/180,dx=Math.sin(th),dy=-Math.cos(th),L=Math.abs(er.width*dx)+Math.abs(er.height*dy),t=0.5;"
        "if(L>0)t=0.5+(((pr.left+pr.right)/2-(er.left+er.width/2))*dx+((pr.top+pr.bottom)/2-(er.top+er.height/2))*dy)/L;"
        "t=Math.max(0,Math.min(1,t));if(t<=st[0].p)return st[0].c;"
        "for(var i=1;i<st.length;i++){if(t<=st[i].p){var u=(t-st[i-1].p)/Math.max(1e-6,st[i].p-st[i-1].p),A0=st[i-1].c,B0=st[i].c;"
        "return[A0[0]+(B0[0]-A0[0])*u,A0[1]+(B0[1]-A0[1])*u,A0[2]+(B0[2]-A0[2])*u,A0[3]+(B0[3]-A0[3])*u];}}return st[st.length-1].c;}"
        // What shows behind the field: the backgrounds painted under its centre (an element's gradient layers, then
        // its colour), composited front to back until opaque, out of an iframe into its frame's page. A ground still
        // see-through at the top shows the game behind the overlay, which black stands in for; one with no colour at
        // all is null. The layers come from elementsFromPoint, which leaves out pointer-events:none elements (a
        // backdrop layer behind the field, a vignette in front of it), so it runs under a constructed sheet that
        // makes every element hit-testable, adopted for the call and taken off again (no DOM change for the page to
        // observe); the box and its edge marker are skipped. Its point is in viewport px, a rect's in its own
        // zoom's units (zoomOf). Without elementsFromPoint, the field and its ancestors.
        "function behind(f){var a=[0,0,0,0];"
        "function over(c){if(!c||!(c[3]>0)||a[3]>=0.995)return;var k=(1-a[3])*Math.min(1,c[3]);a=[a[0]+k*c[0],a[1]+k*c[1],a[2]+k*c[2],a[3]+k];}"
        "function paint(e,pr){var cs=e.ownerDocument.defaultView.getComputedStyle(e),gs=grads(cs.backgroundImage||'');"
        "if(gs.length){var er=e.getBoundingClientRect();for(var j=0;j<gs.length;j++)over(gcol(gs[j],er,pr));}over(rgba(cs.backgroundColor));}"
        "function stack(d, x, y) { var w = d.defaultView, s = null;"
        "try { s = new w.CSSStyleSheet(); s.replaceSync('*,*::before,*::after{pointer-events:auto!important}'); d.adoptedStyleSheets = Array.from(d.adoptedStyleSheets).concat([s]); } catch (x2) { s = null; }"
        "try { return d.elementsFromPoint(x, y); } finally { if (s) d.adoptedStyleSheets = Array.from(d.adoptedStyleSheets).filter(sheet => sheet !== s); }}"
        "try{if(!f.ownerDocument.elementsFromPoint)throw 0;var d=f.ownerDocument,fz=zoomOf(f),q=f.getBoundingClientRect(),"
        "x=(q.left+q.right)/2*fz,y=(q.top+q.bottom)/2*fz;"
        "for(var n=0;d&&n<8&&a[3]<0.995;n++){var els=stack(d,x,y);"
        "for(var i=0;i<els.length&&a[3]<0.995;i++){var e=els[i];if(e===box||e===edge)continue;var z=zoomOf(e);"
        "paint(e,{left:x/z,right:x/z,top:y/z,bottom:y/z});}"
        "var fe=d.defaultView.frameElement;if(!fe)break;var r=fe.getBoundingClientRect(),zz=zoomOf(fe);"
        "x=(r.left+fe.clientLeft)*zz+x;y=(r.top+fe.clientTop)*zz+y;d=fe.ownerDocument;}}"
        "catch(x3){a=[0,0,0,0];for(var e=f,pt=f,i=0;e&&i<64&&a[3]<0.995;i++){if(e.nodeType===1)paint(e,pt.getBoundingClientRect());"
        "var p=e.parentNode;if(p&&p.nodeType===1)e=p;else{var w2=e.ownerDocument.defaultView;e=w2&&w2.frameElement;pt=e;}}}"
        "return a[3]>0.01?[a[0],a[1],a[2],1]:null;}"
        // Each colour: the page's --ml-ime-* one, else its --ml-tooltip-* one (bg, fg, border), else the field's
        // (its text colour, what shows behind it, its border or a mix of the two), else the defaults. Unless the
        // page set --ml-ime-bg or -fg, text and ground under 3:1 apart fall back to the defaults. The selected row:
        // --ml-ime-selected-*, else the defaults over the default colours, else the ground mixed toward the text
        // with the text on it, or the two swapped when that is under 3:1.
        "function colors(b){var s=b.style,fg=null,bg=null,bd=null;"
        "try{var f=field();if(f){var cs=f.ownerDocument.defaultView.getComputedStyle(f);fg=rgba(cs.color);bg=behind(f);"
        "var bw=parseFloat(cs.borderTopWidth),bst=cs.borderTopStyle,bc=rgba(cs.borderTopColor);"
        "if(bw>0&&bst!=='none'&&bst!=='hidden'&&bc&&bc[3]>0.1)bd=bc;}}catch(x){fg=bg=bd=null;}"
        "if(!fg||fg[3]<0.5||!bg)fg=bg=bd=null;"
        "function pick(n,d){if(cv(b,'--ml-ime-'+n))return 'var(--ml-ime-'+n+')';"
        "if(cv(b,'--ml-tooltip-'+n))return 'var(--ml-tooltip-'+n+')';return d;}"
        "var own=cv(b,'--ml-ime-bg')||cv(b,'--ml-ime-fg');"
        "s.background=pick('bg',bg?css(bg):'#1e1e20');s.color=pick('fg',fg?css(fg):'#f0f0f0');"
        "s.border='1px solid '+pick('border',bd?css(bd):bg?css(mix(bg,fg,0.35)):'#5c5c60');"
        "var g=getComputedStyle(b),cb=rgba(g.backgroundColor),cf=rgba(g.color),dflt=false;"
        "if(!own&&(!cb||!cf||ratio(cf,cb)<3)){s.background='#1e1e20';s.color='#f0f0f0';"
        "if(!cv(b,'--ml-ime-border'))s.border='1px solid #5c5c60';cb=[30,30,32,1];cf=[240,240,240,1];}"
        "dflt=cb&&cf&&cb[0]===30&&cb[1]===30&&cb[2]===32&&cf[0]===240&&cf[1]===240&&cf[2]===240;"
        "var sb='#5c5c60',sf='#ffffff';"
        "if(!dflt&&cb&&cf){var m=mix(cb,cf,0.3);if(ratio(cf,m)>=3){sb=css(m);sf=css(cf);}else{sb=css(cf);sf=css(cb);}}"
        "selBg=cv(b,'--ml-ime-selected-bg')?'var(--ml-ime-selected-bg)':sb;"
        "selFg=cv(b,'--ml-ime-selected-fg')?'var(--ml-ime-selected-fg)':sf;}"
        // The box sits just below the tooltip (2147483646) and the devMode error banner (2147483647). It lives in
        // <body>, so a page's UI-scale zoom on <body> scales it like the page; page CSS stays out of it and its rows
        // (all:initial). `edge`, a zero-size marker at the window's bottom-right, measures the window in the units
        // getBoundingClientRect reports there, whatever zoom applies.
        "function el(){if(box&&box.parentNode)return box;box=document.createElement('div');box.id='__ml_ime';box.setAttribute('aria-hidden','true');"
        "edge=document.createElement('div');var es=edge.style;es.all='initial';es.position='fixed';es.right='0';es.bottom='0';"
        "es.width='0';es.height='0';es.visibility='hidden';es.pointerEvents='none';"
        "var s=box.style;s.all='initial';s.position='fixed';s.left='0';s.top='0';s.zIndex='2147483645';s.pointerEvents='none';s.display='none';"
        "s.boxSizing='border-box';s.padding='0.2143em 0';s.borderRadius='0.2143em';s.overflow='hidden';"
        "s.maxWidth='min(var(--ml-ime-max-width,34em),90vw)';"
        "s.boxShadow='0 2px 8px rgba(0,0,0,0.45)';var host=document.body||document.documentElement;host.appendChild(box);host.appendChild(edge);return box;}"
        "function hide(){if(box)box.style.display='none';}"
        "function row(t,on){var d=document.createElement('div'),s=d.style;s.all='initial';s.display='block';s.font='inherit';s.color='inherit';"
        "s.padding='0.0714em 0.714em';s.whiteSpace='nowrap';s.overflow='hidden';s.textOverflow='ellipsis';d.textContent=t;"
        "if(on){s.background=selBg;s.color=selFg;}return d;}"
        // Below the anchor, else above it, kept in the window. Placement works in getBoundingClientRect's units: `k`
        // is those units per CSS px of the box's own left/top (measured), the window's size in them is the edge
        // marker's position, and the anchor's viewport px scale into them by that size over innerWidth/innerHeight.
        "function draw(m){var c=m.candidates||[],a=m.anchor;if(!c.length||!a){hide();return;}"
        "var b=el();font(b);colors(b);b.textContent='';for(var i=0;i<c.length;i++)b.appendChild(row((i+1)+'. '+c[i],i===m.selectedIndex));"
        "b.style.display='block';b.style.left='0';b.style.top='0';var b0=b.getBoundingClientRect();b.style.left='100px';"
        "var k=(b.getBoundingClientRect().left-b0.left)/100;if(!(k>0))k=1;b.style.left='0';"
        "var er=edge.getBoundingClientRect(),w=er.left,h=er.top,u=innerWidth>0&&w>0?w/innerWidth:1,v=innerHeight>0&&h>0?h/innerHeight:1;"
        "var br=b.getBoundingClientRect(),g=4*k,l=a.x*u,y=a.y*v,ah=a.h*v,fe=document.activeElement;"
        // A single-line field of this page: the field's own top and bottom, so the box keeps clear of its border
        // (its rect is in units of its own zoom: carried into the box's).
        "if(fe&&(fe.tagName||'').toUpperCase()==='INPUT'){var fq=fe.getBoundingClientRect(),fz=zoomOf(fe)/zoomOf(b),"
        "fr={left:fq.left*fz,right:fq.right*fz,top:fq.top*fz,bottom:fq.bottom*fz},cy=y+ah/2;"
        "if(l>=fr.left-1&&l<=fr.right+1&&cy>=fr.top&&cy<=fr.bottom){y=fr.top;ah=fr.bottom-fr.top;}}"
        "var t=y+ah+2*k;"
        "if(l+br.width>w-g)l=w-g-br.width;if(l<g)l=g;if(t+br.height>h-g)t=Math.max(g,y-2*k-br.height);"
        "b.style.left=Math.round((l-b0.left)/k)+'px';b.style.top=Math.round((t-b0.top)/k)+'px';}"
        "window.magelight.on('__ime',function(a){var m;try{m=JSON.parse(a);}catch(e){return;}"
        "var go=true;try{go=window.dispatchEvent(new CustomEvent('magelight:ime',{cancelable:true,detail:m}));}catch(x){}"
        "if(go&&m.state!=='end'&&!offFocus())draw(m);else hide();});})();";
}
