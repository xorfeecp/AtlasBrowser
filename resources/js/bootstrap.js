// Injected into every document (AddScriptToExecuteOnDocumentCreated).
// Talks to the host through chrome.webview.postMessage({type: ...}).
(function () {
  if (window.__sbBoot || !window.chrome || !chrome.webview) return;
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
  window.__sbMedia = {
    toggle: function () {
      var els = mediaEls(), playing = els.filter(function (m) { return !m.paused; });
      if (playing.length) {
        if (handlers.pause) handlers.pause({ action: 'pause' }); else playing.forEach(function (m) { m.pause(); });
      } else {
        if (handlers.play) handlers.play({ action: 'play' }); else if (els[0]) els[0].play();
      }
    },
    next: function () {
      if (handlers.nexttrack) { handlers.nexttrack({ action: 'nexttrack' }); return true; }
      var v = mediaEls().filter(function (m) { return !m.paused; })[0];
      if (v && isFinite(v.duration)) { v.currentTime = Math.min(v.duration, v.currentTime + 10); return true; }
      return false;
    },
    previous: function () {
      if (handlers.previoustrack) { handlers.previoustrack({ action: 'previoustrack' }); return true; }
      var v = mediaEls()[0]; if (v) v.currentTime = Math.max(0, v.currentTime - 10);
      return !!v;
    },
    state: function () {
      var md = navigator.mediaSession && navigator.mediaSession.metadata;
      var art = md && md.artwork && md.artwork.length ? md.artwork[md.artwork.length - 1].src : '';
      return {
        title: md ? md.title : document.title,
        artist: md ? md.artist : location.hostname,
        artwork: art,
        playing: mediaEls().some(function (m) { return !m.paused; }),
        canNext: !!handlers.nexttrack
      };
    }
  };
  if (isTop) {
    var report = function () { post({ type: 'media', state: window.__sbMedia.state() }); };
    document.addEventListener('play', report, true);
    document.addEventListener('pause', report, true);
    document.addEventListener('loadedmetadata', report, true);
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
