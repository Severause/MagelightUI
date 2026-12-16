import type { HostInfo, PageCore } from './types.js';

/**
 * A stand-in `window.magelight` for a plain browser: lets you develop a
 * page with `vite dev`, inject payloads on any channel from a floating
 * panel, and see what the page sent. Installed by `ensureCore()` when no
 * host is present; never installed in the game.
 */
export interface MockOptions {
  /** show the floating panel (default: true when a document exists) */
  panel?: boolean;
  /** pretend to be this host (default: a dev host with every capability) */
  info?: Partial<HostInfo>;
  /** called for every page → host send */
  onSend?: (channel: string, payload: string) => void;
  /** files `magelight.files` serves, by path relative to Data (`/` separators), as text; none by default */
  files?: Record<string, string>;
}

export function installMock(opts: MockOptions = {}): PageCore {
  const subs: Record<string, Array<(arg: string) => void>> = Object.create(null);
  let queue: Array<{ channel: string; arg: string; size: number }> = [];
  const latest = new Set<string>();
  let units = 0;
  let warned = false;
  function overflow() {
    if (!warned) console.warn('[magelight] replay buffer full, dropping messages');
    warned = true;
  }
  function take(channel: string): string[] {
    const found: string[] = [];
    queue = queue.filter(m => {
      if (m.channel !== channel) return true;
      units -= m.size;
      found.push(m.arg);
      return false;
    });
    return found;
  }
  function buffer(channel: string, arg: string) {
    const size = channel.length + arg.length;
    if (size > 2097152) return overflow();
    if (latest.has(channel)) take(channel);
    while (queue.length >= 256 || units + size > 2097152) {
      units -= queue.shift()!.size;
      overflow();
    }
    queue.push({ channel, arg, size });
    units += size;
  }
  const sent: Array<{ channel: string; payload: string }> = [];

  const info: HostInfo = {
    // Pretend to be a current host: version gates (host.atLeast, HostGate
    // minVersion) must pass so version-gated pages can be iterated in the
    // browser. Override with opts.info to test the gate UI itself.
    version: '99.0.0-mock',
    versionNumber: 990000,
    viewId: 1,
    modId: 'Mock',
    viewName: 'dev',
    // The canonical capability set: keep in step with the host's QueryCapability names.
    // Values are the browser-mock truth: no GPU/VR/native powers, the
    // always-on page/logic capabilities on, the browser's own network open
    // (loopback / networkPolicy). `mock` flags the mock itself.
    capabilities: { gpu: 0, textureImage: 0, clipPathHole: 0, pause: 1, events: 1, clipboard: 1,
                    networkDeny: 0, sessions: 1, manifest: 1, http: 0, vr: 0, hotkeys: 1, evaljs: 1,
                    pagebridge: 1, cutout: 0, hibernate: 0, inspector: 0, ime: 0, loopback: 1, csp: 0,
                    escapeCapture: 0, viewOrder: 0, scrollStep: 0, networkPolicy: 1, sound: 0, freezeWorld: 0, consoleLog: 0,
                    loadStagger: 0, loadOnShow: 0, cursor: 0, cursorTint: 0, rebuildScale: 0, keyboardTheme: 0, prepaint: 0,
                    uiModeCancel: 0, hostThemeReply: 0, tooltips: 0, scriptErrors: 0, pageVisibility: 0, keyboardCode: 0,
                    auxButtons: 0, imeCandidates: 0, gamepad: 0, pageThread: 0, vrGaze: 0, mainMenu: 0,
                    polledKeys: 0, focusShare: 0, hitTest: 0, pageRoot: 0, loadingScreen: 0, a11y: 0, uiModeView: 0, launcher: 0, readFolders: 1, mock: 1 },
    dev: true,
    runtimeUrl: '',
    ...opts.info,
  };

  const core: PageCore = {
    send(channel, payload) {
      const a = payload == null ? '' : typeof payload === 'string' ? payload : JSON.stringify(payload);
      sent.push({ channel, payload: a });
      opts.onSend?.(channel, a);
      log(`→ ${channel}(${a.length > 120 ? a.slice(0, 120) + '…' : a})`);
    },
    on(channel, fn) {
      (subs[channel] ??= []).push(fn);
      const b = take(channel);
      if (b.length) {
        // Host parity: one throwing handler does not kill the rest of the
        // buffer or propagate into the subscribe call site.
        for (const arg of b) {
          try {
            fn(arg);
          } catch (e) {
            console.error(`[magelight mock] replay for ${channel} threw`, e);
          }
        }
      }
      return () => core.off(channel, fn);
    },
    off(channel, fn) {
      const s = subs[channel];
      if (!s) return;
      const i = s.indexOf(fn);
      if (i >= 0) s.splice(i, 1);
      if (!s.length) delete subs[channel];
    },
    _dispatch(channel, arg) {
      const s = subs[channel];
      if (!s || !s.length) {
        buffer(channel, arg);
        return;
      }
      for (const fn of s) {
        try {
          fn(arg);
        } catch (e) {
          console.error(`[magelight mock] handler for ${channel} threw`, e);
        }
      }
    },
    pending(channel) {
      return queue.filter(m => m.channel === channel).length;
    },
    replayLatest(channel, on = true) {
      if (!on) { latest.delete(channel); return; }
      latest.add(channel);
      const b = take(channel);
      if (b.length) buffer(channel, b[b.length - 1]!);
    },
    // No VR keyboard or drawn cursor in a browser: record it as a send on the host's channel.
    hostTheme(theme) {
      const a = theme == null ? '' : JSON.stringify(theme);
      sent.push({ channel: '__hosttheme', payload: a });
      opts.onSend?.('__hosttheme', a);
      log(`→ hostTheme(${a.length > 120 ? a.slice(0, 120) + '…' : a})`);
    },
    // No audio in a browser mock — just say what would have played.
    sound(name) {
      log(`\u266a sound(${name})`);
    },
    // magelight.files over opts.files: a path is a file when it is a key, a folder when a key starts with it.
    files: (() => {
      const all = opts.files ?? {};
      const norm = (p: string) => String(p ?? '').replace(/\\/g, '/').replace(/^\/+|\/+$/g, '').toLowerCase();
      const clean = (p: string) => String(p ?? '').replace(/\\/g, '/').replace(/^\/+|\/+$/g, '');
      const keys = Object.keys(all).map((k) => ({ key: k, low: norm(k) }));
      const bytes = (k: string) => new TextEncoder().encode(all[k]).length;
      const fail = (code: string, message: string) => Promise.reject(Object.assign(new Error(message), { code }));
      const isDir = (p: string) => keys.some((k) => k.low.startsWith(p ? p + '/' : ''));
      return {
        list(p: string) {
          const d = norm(p);
          log(`\u{1F4C2} files.list(${d})`);
          if (keys.some((k) => k.low === d)) return fail('not-a-folder', 'the path names a file');
          if (!isDir(d)) return fail('not-found', 'no such file or folder');
          const seen = new Map<string, { name: string; dir: boolean; size: number; modified: number }>();
          for (const k of keys) {
            if (!k.low.startsWith(d ? d + '/' : '')) continue;
            const rest = clean(k.key).split('/').slice(d ? d.split('/').length : 0);
            const dir = rest.length > 1;
            const name = rest[0];
            if (!seen.has(name.toLowerCase()))
              seen.set(name.toLowerCase(), { name, dir, size: dir ? 0 : bytes(k.key), modified: 0 });
          }
          const entries = [...seen.values()].sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
          return Promise.resolve({ entries, truncated: false });
        },
        stat(p: string) {
          const d = norm(p);
          const f = keys.find((k) => k.low === d);
          if (f) return Promise.resolve({ dir: false, size: bytes(f.key), modified: 0 });
          return isDir(d) ? Promise.resolve({ dir: true, size: 0, modified: 0 }) : fail('not-found', 'no such file or folder');
        },
        read(p: string, o?: { as?: 'text' | 'base64' }) {
          const d = norm(p);
          log(`\u{1F4C4} files.read(${d})`);
          const f = keys.find((k) => k.low === d);
          if (!f) return isDir(d) ? fail('not-a-file', 'the path names a folder') : fail('not-found', 'no such file or folder');
          const text = all[f.key];
          if (o?.as !== 'base64') return Promise.resolve(text);
          let bin = '';
          for (const b of new TextEncoder().encode(text)) bin += String.fromCharCode(b);
          return Promise.resolve(btoa(bin));
        },
      };
    })(),
    // No screen reader in a browser: say what it would have read.
    a11y: {
      announce(text, o) {
        log(`\u{1F50A} announce(${o?.assertive ? 'assertive' : 'polite'}: ${String(text).slice(0, 120)})`);
      },
    },
  };

  window.__MAGELIGHT__ = info;
  window.magelight = core;
  (window as unknown as { __MAGELIGHT_MOCK__: { sent: typeof sent; core: PageCore } }).__MAGELIGHT_MOCK__ = { sent, core };

  let logEl: HTMLElement | null = null;
  function log(line: string) {
    if (logEl) {
      const d = document.createElement('div');
      d.textContent = line;
      logEl.prepend(d);
      while (logEl.childElementCount > 40) logEl.lastElementChild?.remove();
    }
  }

  const wantPanel = opts.panel ?? typeof document !== 'undefined';
  if (wantPanel) {
    const mount = () => {
      if (!document.body || document.getElementById('__ml_mock')) return;
      const root = document.createElement('div');
      root.id = '__ml_mock';
      root.innerHTML =
        `<style>#__ml_mock{position:fixed;right:8px;bottom:8px;z-index:2147483000;width:340px;font:12px/1.4 system-ui,sans-serif;` +
        `background:#1e1e1e;color:#ddd;border:1px solid #555;border-radius:6px;box-shadow:0 4px 18px #0008}` +
        `#__ml_mock header{padding:6px 10px;background:#2c2c2c;border-radius:6px 6px 0 0;cursor:pointer;display:flex;justify-content:space-between}` +
        `#__ml_mock .b{padding:8px 10px;display:none}#__ml_mock.open .b{display:block}` +
        `#__ml_mock input,#__ml_mock textarea{width:100%;box-sizing:border-box;background:#111;color:#eee;border:1px solid #444;border-radius:3px;padding:4px;font:12px monospace;margin:2px 0}` +
        `#__ml_mock textarea{height:70px}#__ml_mock button{margin-top:4px;padding:4px 10px;background:#3a5;color:#fff;border:0;border-radius:3px;cursor:pointer}` +
        `#__ml_mock .log{margin-top:8px;max-height:140px;overflow:auto;font:11px monospace;color:#9c9;border-top:1px solid #333;padding-top:4px}</style>` +
        `<header><span>Magelight mock host</span><span>▴</span></header><div class="b">` +
        `<input placeholder="channel (e.g. pageData)"><textarea placeholder='payload (JSON or text)'></textarea>` +
        `<button>Dispatch to page</button><div class="log"></div></div>`;
      document.body.appendChild(root);
      const header = root.querySelector('header')!;
      header.addEventListener('click', () => root.classList.toggle('open'));
      const [chan] = Array.from(root.querySelectorAll('input'));
      const ta = root.querySelector('textarea')!;
      root.querySelector('button')!.addEventListener('click', () => {
        if (!chan.value) return;
        core._dispatch(chan.value, ta.value);
        log(`← ${chan.value}(${ta.value.length} chars)`);
      });
      logEl = root.querySelector('.log');
    };
    if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', mount);
    else mount();
  }
  return core;
}
