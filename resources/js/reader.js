// Reading mode extractor: a compact Readability-style heuristic.
// Returns {title, byline, site, html, lang} as the ExecuteScript result.
(function () {
  function textLen(el) { return (el.innerText || '').trim().length; }
  function linkDensity(el) {
    var t = textLen(el) || 1, l = 0;
    el.querySelectorAll('a').forEach(function (a) { l += textLen(a); });
    return l / t;
  }
  var root = document.querySelector('article, [role="main"] article, main article') ||
             document.querySelector('[itemprop="articleBody"], .post-content, .entry-content, .article-body');
  if (!root) {
    var best = null, bestScore = 0;
    document.querySelectorAll('p').forEach(function (p) {
      var parent = p.parentElement; if (!parent) return;
      var len = textLen(p); if (len < 60) return;
      parent.__sbScore = (parent.__sbScore || 0) + Math.min(len / 100, 3) + 1;
      if (parent.parentElement) parent.parentElement.__sbScore = (parent.parentElement.__sbScore || 0) + 0.5;
    });
    document.querySelectorAll('div, section, main, td').forEach(function (el) {
      if (!el.__sbScore) return;
      var s = el.__sbScore * (1 - linkDensity(el));
      if (s > bestScore) { bestScore = s; best = el; }
    });
    root = best || document.body;
  }
  var keep = { P:1, H1:1, H2:1, H3:1, H4:1, H5:1, H6:1, UL:1, OL:1, LI:1, BLOCKQUOTE:1, PRE:1, CODE:1, IMG:1,
               FIGURE:1, FIGCAPTION:1, A:1, EM:1, STRONG:1, B:1, I:1, TABLE:1, THEAD:1, TBODY:1, TR:1, TD:1,
               TH:1, BR:1, HR:1, SUP:1, SUB:1, PICTURE:1, DL:1, DT:1, DD:1 };
  var drop = { SCRIPT:1, STYLE:1, NOSCRIPT:1, IFRAME:1, FORM:1, BUTTON:1, INPUT:1, NAV:1, ASIDE:1, FOOTER:1,
               SVG:1, CANVAS:1, VIDEO:1, AUDIO:1, OBJECT:1, SELECT:1 };
  function clean(node, out) {
    node.childNodes.forEach(function (c) {
      if (c.nodeType === 3) { out.appendChild(document.createTextNode(c.textContent)); return; }
      if (c.nodeType !== 1 || drop[c.tagName]) return;
      var cls = (c.className && c.className.baseVal === undefined ? c.className : '') + ' ' + (c.id || '');
      if (/share|social|comment|related|promo|newsletter|advert|sponsor|cookie|subscribe/i.test(cls) && linkDensity(c) > 0.3) return;
      if (keep[c.tagName]) {
        var n = document.createElement(c.tagName);
        if (c.tagName === 'A') n.href = c.href;
        if (c.tagName === 'IMG') {
          var src = c.currentSrc || c.src || c.getAttribute('data-src');
          if (!src) return;
          n.src = src; n.alt = c.alt || '';
        }
        clean(c, n);
        out.appendChild(n);
      } else {
        clean(c, out);
      }
    });
  }
  var container = document.createElement('div');
  clean(root, container);
  var meta = function (n) { var m = document.querySelector('meta[name="' + n + '"],meta[property="' + n + '"]'); return m ? m.content : ''; };
  var h1 = root.querySelector('h1');
  return {
    title: meta('og:title') || (h1 ? h1.innerText : '') || document.title,
    byline: meta('author') || meta('article:author') || '',
    site: meta('og:site_name') || location.hostname,
    html: container.innerHTML,
    lang: document.documentElement.lang || 'en'
  };
})();
