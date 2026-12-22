// Injected into every document (AddScriptToExecuteOnDocumentCreated).
// Talks to the host through chrome.webview.postMessage({type: ...}).
(function () {
  if (window.__sbBoot || !window.chrome || !chrome.webview) return;
  // Extension pages (popups, options, background pages) belong to the extension: no Peek, link, zoom, media or
  // password hooks there. They changed how extension UIs behave (Shift/Ctrl+click, Enter in password fields).
  if (location.protocol === 'chrome-extension:' || location.protocol === 'devtools:') return;
  window.__sbBoot = true;
  var post = function (m) { try { chrome.webview.postMessage(m); } catch (e) {} };
  var isTop = window.top === window;

  // ---- Peek at a link: Shift+Click opens a floating preview -------------
  document.addEventListener('click', function (e) {
    if (!e.shiftKey || e.button !== 0 || e.ctrlKey || e.metaKey || e.altKey) return;
    var a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (!a || !a.href || a.href.indexOf('javascript:') === 0) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    post({ type: 'peek', url: a.href });
  }, true);

  // ---- What's Playing: remember the page's media-session handlers --------
  var handlers = {};
  if (navigator.mediaSession && navigator.mediaSession.setActionHandler) {
    var orig = navigator.mediaSession.setActionHandler.bind(navigator.mediaSession);
    navigator.mediaSession.setActionHandler = function (action, fn) {
      handlers[action] = fn;
      try { return orig(action, fn); } catch (e) {}
    };
  }
  function mediaEls() { return Array.prototype.slice.call(document.querySelectorAll('video,audio')); }
  // The element the controls act on: the one playing, else the one that played last, else the first.
  function primary() {
    var els = mediaEls();
    var p = els.filter(function (m) { return !m.paused; })[0];
    if (p) return p;
    var started = els.filter(function (m) { return m.currentTime > 0; });
    return started[0] || els[0] || null;
  }
  window.__sbMedia = {
    toggle: function () {
      var els = mediaEls(), playing = els.filter(function (m) { return !m.paused; });
      if (playing.length) {
        if (handlers.pause) handlers.pause({ action: 'pause' }); else playing.forEach(function (m) { m.pause(); });
      } else {
        if (handlers.play) handlers.play({ action: 'play' }); else { var v = primary(); if (v) v.play(); }
      }
      return true;
    },
    next: function () {
      if (handlers.nexttrack) { handlers.nexttrack({ action: 'nexttrack' }); return true; }
      var v = primary();
      if (v && isFinite(v.duration)) { v.currentTime = Math.min(v.duration, v.currentTime + 10); return true; }
      return false;
    },
    previous: function () {
      if (handlers.previoustrack) { handlers.previoustrack({ action: 'previoustrack' }); return true; }
      var v = primary(); if (v) v.currentTime = Math.max(0, v.currentTime - 10);
      return !!v;
    },
    seek: function (t) {
      if (handlers.seekto) { try { handlers.seekto({ action: 'seekto', seekTime: t }); return true; } catch (e) {} }
      var v = primary(); if (v && isFinite(v.duration)) { v.currentTime = Math.max(0, Math.min(v.duration, t)); return true; }
      return false;
    },
    setVolume: function (x) { var v = primary(); if (v) { v.volume = Math.max(0, Math.min(1, x)); if (x > 0) v.muted = false; } return !!v; },
    setMuted: function (on) { var v = primary(); if (v) v.muted = !!on; return !!v; },
    setLoop: function (on) { var v = primary(); if (v) v.loop = !!on; return !!v; },
    pauseAll: function () { mediaEls().forEach(function (m) { try { m.pause(); } catch (e) {} }); return true; },
    state: function () {
      var md = navigator.mediaSession && navigator.mediaSession.metadata;
      var art = md && md.artwork && md.artwork.length ? md.artwork[md.artwork.length - 1].src : '';
      var v = primary();
      return {
        hasMedia: !!v,
        title: md && md.title ? md.title : document.title,
        artist: md && md.artist ? md.artist : '',
        site: location.hostname,
        artwork: art,
        playing: mediaEls().some(function (m) { return !m.paused; }),
        canNext: !!handlers.nexttrack,
        canPrev: !!handlers.previoustrack,
        position: v ? v.currentTime : 0,
        duration: v && isFinite(v.duration) ? v.duration : -1,
        volume: v ? v.volume : 1,
        muted: v ? v.muted : false,
        loop: v ? v.loop : false
      };
    }
  };
  if (isTop) {
    var report = function () { post({ type: 'media', state: window.__sbMedia.state() }); };
    ['play', 'pause', 'loadedmetadata', 'durationchange', 'volumechange', 'ended', 'emptied'].forEach(function (ev) {
      document.addEventListener(ev, report, true);
    });
  }

  // ---- Lazy background tabs: middle-click / Ctrl+click opens the link unloaded (0 MB until shown)
  function bgLink(e) {
    var a = e.target && e.target.closest ? e.target.closest('a[href]') : null;
    if (!a || !/^https?:/i.test(a.href) || a.hasAttribute('download')) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    post({ type: 'open-bg', url: a.href });
  }
  document.addEventListener('auxclick', function (e) { if (e.button === 1) bgLink(e); }, true);
  document.addEventListener('click', function (e) {
    if (e.button === 0 && (e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey) bgLink(e);
  }, true);

  // ---- Scroll progress for the active tab card -----------------------------
  if (isTop) {
    var scrollTimer = 0, lastP = -1;
    var sendScroll = function () {
      scrollTimer = 0;
      var d = document.documentElement, max = Math.max(1, (d.scrollHeight || 0) - window.innerHeight);
      var p = Math.max(0, Math.min(1, (window.scrollY || d.scrollTop || 0) / max));
      if ((d.scrollHeight || 0) <= window.innerHeight + 4) p = 0;
      p = Math.round(p * 100) / 100;
      if (p !== lastP) { lastP = p; post({ type: 'scroll', p: p }); }
    };
    window.addEventListener('scroll', function () { if (!scrollTimer) scrollTimer = setTimeout(sendScroll, 120); }, { passive: true });
    window.addEventListener('load', sendScroll);
  }

  // Ctrl+wheel / touchpad pinch: the shell owns zoom (per-domain prefs + Auto-Fit), so forward one step per notch.
  {
    var zoomAcc = 0, zoomLast = 0;
    window.addEventListener('wheel', function (e) {
      if (!e.ctrlKey) return;
      e.preventDefault();
      zoomAcc += e.deltaY;
      var now = Date.now();
      if (Math.abs(zoomAcc) < 40 || now - zoomLast < 90) return;
      post({ type: 'zoom', dir: zoomAcc < 0 ? 1 : -1 });
      zoomAcc = 0; zoomLast = now;
    }, { passive: false, capture: true });
  }

  // ---- Password vault: announce login forms, offer to save on submit -------
  if (isTop) {
    var pwField = function () {
      var list = document.querySelectorAll('input[type="password"]');
      for (var i = 0; i < list.length; i++) if (list[i].offsetParent !== null) return list[i];
      return null;
    };
    var userFieldFor = function (pw) {
      var scope = pw.form || document;
      var inputs = scope.querySelectorAll('input[type="email"],input[type="text"],input[autocomplete="username"],input:not([type])');
      var best = null;
      for (var i = 0; i < inputs.length; i++) {
        var el = inputs[i];
        if (el.offsetParent === null) continue;
        if (el.compareDocumentPosition(pw) & Node.DOCUMENT_POSITION_FOLLOWING) best = el;
      }
      return best;
    };
    var announced = false;
    var announce = function () {
      if (announced || !pwField()) return;
      announced = true;
      post({ type: 'pw-form' });
    };
    document.addEventListener('DOMContentLoaded', announce);
    window.addEventListener('load', function () { announce(); setTimeout(announce, 1500); });
    var capture = function () {
      var pw = pwField();
      if (!pw || !pw.value) return;
      var u = userFieldFor(pw);
      post({ type: 'pw-submit', user: u ? u.value : '', pass: pw.value });
    };
    document.addEventListener('submit', capture, true);
    document.addEventListener('keydown', function (e) {
      if (e.key === 'Enter' && e.target && e.target.type === 'password') capture();
    }, true);
    document.addEventListener('click', function (e) {
      var b = e.target && e.target.closest ? e.target.closest('button,input[type="submit"]') : null;
      if (b && pwField()) setTimeout(capture, 0);
    }, true);
    window.__sbFill = function (user, pass) {
      var pw = pwField();
      if (!pw) return false;
      var set = function (el, v) {
        var d = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, 'value');
        d.set.call(el, v);
        el.dispatchEvent(new Event('input', { bubbles: true }));
        el.dispatchEvent(new Event('change', { bubbles: true }));
      };
      var u = userFieldFor(pw);
      if (u && user) set(u, user);
      set(pw, pass);
      return true;
    };
  }

  // ---- Chrome Web Store: "Add to Chrome" installs here (the store's own install API doesn't exist in WebView2) ----
  if (isTop && /(^|\.)chrome(webstore)?\.google\.com$/.test(location.hostname)) {
    // The browser already sends a plain desktop Chrome User-Agent here (no "Edg/"); make the client-hint brands
    // agree, so the store treats Atlas as Chrome and enables "Add to Chrome".
    try {
      var ver = ((navigator.userAgent.match(/Chrome\/(\d+)/) || [])[1]) || '131';
      var brands = [{ brand: 'Google Chrome', version: ver }, { brand: 'Chromium', version: ver }, { brand: 'Not_A Brand', version: '24' }];
      if (navigator.userAgentData) {
        var real = navigator.userAgentData;
        Object.defineProperty(navigator, 'userAgentData', { configurable: true, get: function () {
          return { brands: brands, mobile: false, platform: real.platform || 'Windows',
                   getHighEntropyValues: function (h) { return real.getHighEntropyValues(h).then(function (v) {
                     v.brands = brands; v.fullVersionList = brands.map(function (b) { return { brand: b.brand, version: b.version + '.0.0.0' }; });
                     return v; }); },
                   toJSON: function () { return { brands: brands, mobile: false, platform: real.platform || 'Windows' }; } };
        } });
      }
    } catch (e) {}
    var storeId = function () { var m = location.pathname.match(/\/([a-p]{32})(?:[\/?#]|$)/); return m ? m[1] : ''; };
    var isAdd = function (el) {
      var t = ((el.innerText || el.textContent || '') + ' ' + (el.getAttribute('aria-label') || '')).trim().toLowerCase();
      return /^(add to (chrome|edge|browser)|get|install)\b/.test(t) || t.indexOf('add to chrome') >= 0;
    };
    document.addEventListener('click', function (e) {
      var b = e.target && e.target.closest ? e.target.closest('button,[role="button"],a') : null;
      var id = storeId();
      if (!b || !id || !isAdd(b)) return;
      e.preventDefault(); e.stopImmediatePropagation();
      post({ type: 'crx-install', id: id });
    }, true);
    // The store greys the button out for browsers it doesn't recognise: re-enable it.
    var enable = function () {
      if (!storeId()) return;
      document.querySelectorAll('button[disabled],button[aria-disabled="true"]').forEach(function (b) {
        if (isAdd(b)) { b.disabled = false; b.removeAttribute('aria-disabled'); b.style.pointerEvents = 'auto'; }
      });
    };
    var enableQueued = 0;
    new MutationObserver(function () { if (!enableQueued) enableQueued = requestAnimationFrame(function () { enableQueued = 0; enable(); }); })
      .observe(document.documentElement, { childList: true, subtree: true });
  }

  // ---- Reading mode: announce a site's own Markdown, if it links one -----
  if (isTop) {
    document.addEventListener('DOMContentLoaded', function () {
      var l = document.querySelector('link[rel="alternate"][type="text/markdown"],link[rel="alternate"][type="text/x-markdown"]');
      if (l && l.href) post({ type: 'markdown-link', url: l.href });
      post({ type: 'page-lang', lang: (document.documentElement.lang || '').toLowerCase() });
    });
  }
})();
