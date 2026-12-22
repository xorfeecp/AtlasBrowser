chrome.runtime.onInstalled.addListener(function () {
  chrome.action.setBadgeText({ text: '5' });
  chrome.action.setBadgeBackgroundColor({ color: '#16A34A' });
});
chrome.action.onClicked.addListener(function (tab) {
  chrome.storage.local.set({ clicked: (tab && tab.url) || 'no tab', clickedTabId: tab ? tab.id : -2 });
  chrome.action.setBadgeText({ text: '6' });
});
chrome.commands.onCommand.addListener(function (cmd) { chrome.storage.local.set({ cmd: cmd }); });
