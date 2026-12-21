// Background service worker: seeds storage on install and answers pings from content scripts.
chrome.runtime.onInstalled.addListener(() => {
  chrome.storage.local.get(['installedAt'], (v) => {
    if (!v.installedAt) chrome.storage.local.set({ installedAt: Date.now(), clicks: 0 });
  });
});
chrome.runtime.onMessage.addListener((msg, sender, sendResponse) => {
  if (msg && msg.type === 'ping') {
    chrome.storage.local.get(['installedAt', 'clicks'], (v) =>
      sendResponse({ pong: true, installedAt: v.installedAt || 0, clicks: v.clicks || 0, tabUrl: sender.tab ? sender.tab.url : '' }));
    return true;   // async response
  }
});
