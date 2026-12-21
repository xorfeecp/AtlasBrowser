// Content script: marks the page, round-trips to the service worker, and accepts a message from the popup.
document.documentElement.setAttribute('data-atlas-ext', 'injected');
chrome.runtime.sendMessage({ type: 'ping' }, (r) => {
  const err = chrome.runtime.lastError ? chrome.runtime.lastError.message : '';
  document.documentElement.setAttribute('data-atlas-bg', r && r.pong ? ('ok:' + r.installedAt + ':' + r.clicks) : ('err:' + err));
});
chrome.runtime.onMessage.addListener((m, sender, reply) => {
  if (m && m.type === 'mark') {
    document.documentElement.setAttribute('data-atlas-popup', 'received');
    reply({ ok: true });
  }
});
