#include "features/Reader.h"
#include "core/WebView.h"
#include <QFile>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <algorithm>

namespace sb {

Reader* Reader::instance() {
    static Reader* r = new Reader;
    return r;
}

static QString res(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString Reader::wrap(const QString& title, const QString& site, const QString& byline, const QString& body,
                     const QString& badge) {
    static const QString css = res(":/js/reader.css");
    static const QString bar = R"HTML(
<div id="bar">
  <span class="chip"><svg viewBox="0 0 16 16"><path d="M8 4.6C6.6 3.4 4.6 3 2.2 3.2V12c2.4-.2 4.4.2 5.8 1.2 1.4-1 3.4-1.4 5.8-1.2V3.2C11.4 3 9.4 3.4 8 4.6zM8 4.6v8.6"/></svg>Reader Mode</span><span class="sep"></span>
  <button id="fm" class="sq" title="Smaller text">A&#8722;</button><span class="lbl" id="fs">17</span><button id="fp" class="sq" title="Larger text">A+</button>
  <span class="sep"></span>
  <button id="tw" class="tint" title="White" style="background:#FFFFFF"></button><button id="tp" class="tint on" title="Warm Sepia" style="background:#F6EFE2"></button><button id="tg" class="tint" title="Soft Gray" style="background:#F3F4F6"></button>
  <span class="sep"></span>
  <button id="cp"><svg viewBox="0 0 16 16"><rect x="5.5" y="5.5" width="8" height="8" rx="1.6"/><path d="M3 10.5h-.5v-8h8V3"/></svg>Copy Markdown</button>
  <button id="cl" title="Close Reader Mode">Close (Esc)</button>
</div>
<script>
(function(){
  var root=document.documentElement, fs=17;
  try{ fs=parseInt(localStorage.getItem('sb.reader.fs')||'17',10)||17; }catch(e){}
  function setFs(n){ fs=Math.max(13,Math.min(26,n)); root.style.setProperty('--fs',fs+'px'); document.getElementById('fs').textContent=fs; try{localStorage.setItem('sb.reader.fs',fs);}catch(e){} }
  function setTheme(t){ root.setAttribute('data-theme',t); document.getElementById('tp').classList.toggle('on',t==='paper'); document.getElementById('tw').classList.toggle('on',t==='white'); document.getElementById('tg').classList.toggle('on',t==='gray'); try{localStorage.setItem('sb.reader.theme',t);}catch(e){} }
  var th='paper'; try{ th=localStorage.getItem('sb.reader.theme')||'paper'; }catch(e){}
  setFs(fs); setTheme(th);
  document.getElementById('fm').onclick=function(){setFs(fs-1)};
  document.getElementById('fp').onclick=function(){setFs(fs+1)};
  document.getElementById('tp').onclick=function(){setTheme('paper')};
  document.getElementById('tw').onclick=function(){setTheme('white')};
  document.getElementById('tg').onclick=function(){setTheme('gray')};
  document.getElementById('cl').onclick=function(){ try{ window.chrome.webview.postMessage({type:'closeReader'}); }catch(e){ history.back(); } };
  document.addEventListener('keydown',function(e){ if(e.key==='Escape'){ document.getElementById('cl').onclick(); } });
  function md(n){
    if(n.nodeType===3) return n.textContent.replace(/\s+/g,' ');
    if(n.nodeType!==1) return '';
    var t=n.tagName.toLowerCase(), c=Array.prototype.map.call(n.childNodes,md).join('');
    if(/^h[1-6]$/.test(t)) return '\n\n'+'#'.repeat(+t[1])+' '+c.trim()+'\n\n';
    if(t==='p') return '\n\n'+c.trim()+'\n\n';
    if(t==='br') return '\n';
    if(t==='li') return '\n- '+c.trim();
    if(t==='ul'||t==='ol') return '\n'+c+'\n';
    if(t==='strong'||t==='b') return '**'+c+'**';
    if(t==='em'||t==='i') return '*'+c+'*';
    if(t==='code') return n.parentNode.tagName==='PRE'?c:'`'+c+'`';
    if(t==='pre') return '\n\n```\n'+n.textContent+'\n```\n\n';
    if(t==='blockquote') return '\n\n> '+c.trim().replace(/\n/g,'\n> ')+'\n\n';
    if(t==='a') return '['+c+']('+n.getAttribute('href')+')';
    if(t==='img') return '![' + (n.alt||'') + '](' + n.src + ')';
    if(t==='hr') return '\n\n---\n\n';
    return c;
  }
  document.getElementById('cp').onclick=function(){
    var h=document.querySelector('h1.title'), a=document.querySelector('article');
    var text=('# '+(h?h.textContent:'')+'\n'+md(a)).replace(/\n{3,}/g,'\n\n').trim()+'\n';
    var ta=document.createElement('textarea'); ta.value=text; ta.style.cssText='position:fixed;opacity:0'; document.body.appendChild(ta); ta.select();
    try{document.execCommand('copy');}catch(e){} ta.remove();
    var b=document.getElementById('cp'); var o=b.innerHTML; b.textContent='Copied'; setTimeout(function(){b.innerHTML=o;},1400);
  };
})();
</script>)HTML";
    return QString("<!doctype html><html data-theme=\"paper\"><head><meta charset='utf-8'><base target='_blank'>"
                   "<meta name='viewport' content='width=device-width'><title>%1</title><style>%2</style></head>"
                   "<body><header><div class='site'>%3%6</div><h1 class='title'>%1</h1><div class='byline'>%4</div>"
                   "</header><article>%5</article>%7</body></html>")
        .arg(title.toHtmlEscaped(), css, site.toHtmlEscaped(), byline.toHtmlEscaped(), body,
             badge.isEmpty() ? QString() : "<span class='badge'>" + badge.toHtmlEscaped() + "</span>", bar);
}

// Small CommonMark-ish converter: headings, paragraphs, lists, fenced code,
// blockquotes, rules, images, links, bold/italic, inline code.
static QString inlineMd(QString s) {
    s = s.toHtmlEscaped();
    static const QRegularExpression code("`([^`]+)`");
    static const QRegularExpression img(R"(!\[([^\]]*)\]\(([^)\s]+)[^)]*\))");
    static const QRegularExpression link(R"(\[([^\]]+)\]\(([^)\s]+)[^)]*\))");
    static const QRegularExpression bold(R"(\*\*([^*]+)\*\*|__([^_]+)__)");
    static const QRegularExpression ital(R"((?<![*\w])\*([^*\n]+)\*(?!\w)|(?<![_\w])_([^_\n]+)_(?!\w))");
    static const QRegularExpression autolink(R"((?<!["'>=])(https?://[^\s<]+))");
    // protect inline code first
    QStringList codes;
    auto it = code.globalMatch(s);
    QString out;
    qsizetype last = 0;
    while (it.hasNext()) {
        auto m = it.next();
        out += s.mid(last, m.capturedStart() - last) + QString("\x01%1\x01").arg(codes.size());
        codes << "<code>" + m.captured(1) + "</code>";
        last = m.capturedEnd();
    }
    out += s.mid(last);
    out.replace(img, "<img src=\"\\2\" alt=\"\\1\">");
    out.replace(link, "<a href=\"\\2\">\\1</a>");
    out.replace(bold, "<strong>\\1\\2</strong>");
    out.replace(ital, "<em>\\1\\2</em>");
    out.replace(autolink, "<a href=\"\\1\">\\1</a>");
    for (int i = 0; i < codes.size(); ++i) out.replace(QString("\x01%1\x01").arg(i), codes[i]);
    out.replace("href=\"javascript:", "href=\"#", Qt::CaseInsensitive);
    return out;
}

QString Reader::markdownToHtml(const QString& md) {
    const QStringList lines = md.split('\n');
    QString html, para;
    QString listTag;
    bool inCode = false, inQuote = false;
    auto flushPara = [&] { if (!para.trimmed().isEmpty()) html += "<p>" + inlineMd(para.trimmed()) + "</p>\n"; para.clear(); };
    auto closeList = [&] { if (!listTag.isEmpty()) { html += "</" + listTag + ">\n"; listTag.clear(); } };
    auto closeQuote = [&] { if (inQuote) { flushPara(); html += "</blockquote>\n"; inQuote = false; } };
    static const QRegularExpression heading("^(#{1,6})\\s+(.*?)\\s*#*$");
    static const QRegularExpression ul("^\\s*[-*+]\\s+(.*)$");
    static const QRegularExpression ol("^\\s*\\d+[.)]\\s+(.*)$");
    static const QRegularExpression hr("^\\s*([-*_])(\\s*\\1){2,}\\s*$");

    for (QString line : lines) {
        if (line.endsWith('\r')) line.chop(1);
        if (line.trimmed().startsWith("```")) {
            if (!inCode) { flushPara(); closeList(); html += "<pre><code>"; inCode = true; }
            else { html += "</code></pre>\n"; inCode = false; }
            continue;
        }
        if (inCode) { html += line.toHtmlEscaped() + "\n"; continue; }
        if (line.trimmed().isEmpty()) { flushPara(); closeList(); closeQuote(); continue; }
        if (auto m = heading.match(line); m.hasMatch()) {
            flushPara(); closeList(); closeQuote();
            const int lvl = std::max(2, int(m.captured(1).size()));  // the page title is the only h1
            html += QString("<h%1>%2</h%1>\n").arg(lvl).arg(inlineMd(m.captured(2)));
            continue;
        }
        if (hr.match(line).hasMatch()) { flushPara(); closeList(); html += "<hr>\n"; continue; }
        if (line.startsWith('>')) {
            if (!inQuote) { flushPara(); closeList(); html += "<blockquote>"; inQuote = true; }
            para += line.mid(1).trimmed() + ' ';
            continue;
        }
        auto mu = ul.match(line), mo = ol.match(line);
        if (mu.hasMatch() || mo.hasMatch()) {
            flushPara();
            const QString tag = mu.hasMatch() ? "ul" : "ol";
            if (listTag != tag) { closeList(); html += "<" + tag + ">\n"; listTag = tag; }
            html += "<li>" + inlineMd((mu.hasMatch() ? mu : mo).captured(1)) + "</li>\n";
            continue;
        }
        para += line + ' ';
    }
    if (inCode) html += "</code></pre>";
    flushPara(); closeList(); closeQuote();
    return html;
}

void Reader::tryMarkdown(const QList<QUrl>& candidates, int i, std::function<void(const QString&, const QUrl&)> found) {
    if (i >= candidates.size()) { found({}, {}); return; }
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QNetworkRequest req(candidates[i]);
    req.setRawHeader("Accept", "text/markdown, text/plain;q=0.9");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setTransferTimeout(5000);
    auto* reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, candidates, i, found] {
        reply->deleteLater();
        const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
        const QByteArray body = reply->read(2 * 1024 * 1024);
        const bool looksHtml = body.left(256).trimmed().startsWith('<');
        if (reply->error() == QNetworkReply::NoError && !looksHtml && !body.trimmed().isEmpty() &&
            (type.contains("markdown") || type.contains("text/plain"))) {
            found(QString::fromUtf8(body), candidates[i]);
            return;
        }
        tryMarkdown(candidates, i + 1, found);
    });
}

void Reader::build(WebView* page, const QUrl& hint, Done done) {
    const QUrl url = page->url();
    QList<QUrl> candidates;
    if (hint.isValid() && !hint.isEmpty()) candidates << hint;
    if (url.scheme().startsWith("http")) {
        const QString path = url.path();
        if (path.isEmpty() || path == "/") {
            QUrl l = url; l.setPath("/llms.txt"); l.setQuery(QString()); candidates << l;
        } else if (!path.endsWith(".md")) {
            QUrl md = url; md.setPath((path.endsWith('/') ? path.chopped(1) : path) + ".md"); md.setQuery(QString());
            candidates << md;
        }
    }
    QPointer<WebView> guard(page);
    static const QString extractor = res(":/js/reader.js");
    tryMarkdown(candidates, 0, [guard, done, url](const QString& md, const QUrl& from) {
        if (!md.isEmpty()) {
            QString title = url.host();
            static const QRegularExpression h1("^#\\s+(.+)$", QRegularExpression::MultilineOption);
            if (auto m = h1.match(md); m.hasMatch()) title = m.captured(1).trimmed();
            QString body = markdownToHtml(md);
            done(wrap(title, url.host(), from.toString(), body, QObject::tr("Site Markdown")));
            return;
        }
        if (!guard) return;
        guard->executeScript(extractor, [done, url](const QString& json) {
            const QJsonObject o = com::decodeScriptResult(json).toObject();
            if (o.isEmpty()) { done({}); return; }
            done(wrap(o.value("title").toString(), o.value("site").toString(), o.value("byline").toString(),
                      o.value("html").toString(), {}));
        });
    });
}

} // namespace sb
