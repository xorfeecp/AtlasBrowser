// Hide Anything picker (Ctrl+Shift+H). Highlights the hovered element with a
// dashed outline; click to hide it for good, Ctrl+Z to undo, Esc to leave.
(function () {
  if (window.__sbPicker) { window.__sbPicker.stop(); return; }
  var post = function (m) { try { chrome.webview.postMessage(m); } catch (e) {} };
  var box = document.createElement('div');
  box.style.cssText = 'position:fixed;pointer-events:none;z-index:2147483647;border:2px dashed #ff4d6d;' +
    'background:rgba(255,77,109,.08);border-radius:4px;transition:all 60ms ease-out;display:none';
  var tip = document.createElement('div');
  tip.style.cssText = 'position:fixed;z-index:2147483647;left:50%;top:14px;transform:translateX(-50%);' +
    'font:500 12px Inter,Segoe UI,sans-serif;color:#fff;background:rgba(20,20,24,.86);padding:7px 12px;' +
    'border-radius:999px;pointer-events:none;box-shadow:0 6px 24px rgba(0,0,0,.25)';
  tip.textContent = 'Click a box to hide it  ·  Ctrl+Z undo  ·  Esc done';
  document.documentElement.appendChild(box);
  document.documentElement.appendChild(tip);
  var current = null, hidden = [];

  function cssEscape(s) { return window.CSS && CSS.escape ? CSS.escape(s) : s.replace(/[^a-zA-Z0-9_-]/g, '\\$&'); }
  function selectorFor(el) {
    if (el.id && !/\d{3,}/.test(el.id)) return '#' + cssEscape(el.id);
    var parts = [];
    while (el && el.nodeType === 1 && el !== document.documentElement && parts.length < 5) {
      var part = el.tagName.toLowerCase();
      if (el.id && !/\d{3,}/.test(el.id)) { parts.unshift('#' + cssEscape(el.id)); break; }
      var cls = Array.prototype.filter.call(el.classList, function (c) {
        return c.length < 40 && !/\d{4,}|^(is-|has-)?(active|hover|focus|open|visible)/.test(c);
      }).slice(0, 2);
      if (cls.length) part += '.' + cls.map(cssEscape).join('.');
      var parent = el.parentElement;
      if (parent) {
        var same = Array.prototype.filter.call(parent.children, function (c) { return c.tagName === el.tagName; });
        if (same.length > 1 && !cls.length) part += ':nth-of-type(' + (same.indexOf(el) + 1) + ')';
      }
      parts.unshift(part);
      if (document.querySelectorAll(parts.join(' > ')).length === 1) break;
      el = parent;
    }
    return parts.join(' > ');
  }
  function onMove(e) {
    var el = document.elementFromPoint(e.clientX, e.clientY);
    if (!el || el === box || el === tip || el === document.body || el === document.documentElement) return;
    current = el;
    var r = el.getBoundingClientRect();
    box.style.display = 'block';
    box.style.left = r.left - 2 + 'px'; box.style.top = r.top - 2 + 'px';
    box.style.width = r.width + 4 + 'px'; box.style.height = r.height + 4 + 'px';
  }
  function onClick(e) {
    e.preventDefault(); e.stopImmediatePropagation();
    if (!current) return;
    var sel = selectorFor(current);
    hidden.push(current);
    current.style.setProperty('display', 'none', 'important');
    box.style.display = 'none';
    post({ type: 'hide-pick', selector: sel });
  }
  function onKey(e) {
    if (e.key === 'Escape') { e.preventDefault(); stop(); post({ type: 'hide-done' }); }
    else if ((e.ctrlKey || e.metaKey) && (e.key === 'z' || e.key === 'Z')) {
      e.preventDefault();
      var el = hidden.pop(); if (el) el.style.removeProperty('display');
      post({ type: 'hide-undo' });
    }
  }
  function swallow(e) { e.preventDefault(); e.stopImmediatePropagation(); }
  function stop() {
    document.removeEventListener('mousemove', onMove, true);
    document.removeEventListener('click', onClick, true);
    document.removeEventListener('mousedown', swallow, true);
    document.removeEventListener('mouseup', swallow, true);
    document.removeEventListener('keydown', onKey, true);
    box.remove(); tip.remove();
    window.__sbPicker = null;
  }
  document.addEventListener('mousemove', onMove, true);
  document.addEventListener('click', onClick, true);
  document.addEventListener('mousedown', swallow, true);
  document.addEventListener('mouseup', swallow, true);
  document.addEventListener('keydown', onKey, true);
  window.__sbPicker = { stop: stop };
})();
