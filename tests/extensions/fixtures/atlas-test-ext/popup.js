// Records what the popup can do, as JSON on <body data-result>, for the harness to read.
const out = {};
function publish() { document.body.setAttribute('data-result', JSON.stringify(out)); }
chrome.storage.local.get(['installedAt', 'clicks'], (v) => { out.storage = v.installedAt ? 'ok' : 'missing'; out.clicks = v.clicks || 0; publish(); });
try {
  chrome.permissions.getAll((p) => { out.permissions = ((p && p.permissions) || []).join(','); publish(); });
} catch (e) { out.permissions = 'error:' + e.message; publish(); }
try {
  chrome.tabs.query({ active: true, currentWindow: true }, (tabs) => {
    out.shim = !!window.__atlasActiveTabShim;
    out.activeTab = tabs && tabs[0] ? (tabs[0].url || '') : '';
    out.activeTabId = tabs && tabs[0] ? tabs[0].id : -1;
    publish();
    if (tabs && tabs[0] && tabs[0].id >= 0) {
      chrome.tabs.sendMessage(tabs[0].id, { type: 'mark' }, (resp) => {
        out.sendMessage = resp && resp.ok ? 'ok' : ('err:' + ((chrome.runtime.lastError || {}).message || 'no reply'));
        publish();
      });
    }
  });
} catch (e) { out.activeTab = 'error:' + e.message; publish(); }
document.getElementById('b').addEventListener('click', () => {
  chrome.storage.local.get(['clicks'], (v) => chrome.storage.local.set({ clicks: (v.clicks || 0) + 1 }, () => { out.clicked = true; publish(); }));
});
publish();
