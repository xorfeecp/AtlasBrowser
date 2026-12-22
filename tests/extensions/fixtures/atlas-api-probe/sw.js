importScripts('apis.js');
function setup() {
  try { chrome.contextMenus.create({ id: 'atlas-probe', title: 'Atlas probe item', contexts: ['all'] }, function () { void chrome.runtime.lastError; }); } catch (e) {}
  try { chrome.action.setBadgeText({ text: '7' }); chrome.action.setBadgeBackgroundColor({ color: '#7C3AED' }); } catch (e) {}
}
chrome.runtime.onInstalled.addListener(setup);
try { chrome.runtime.onStartup.addListener(setup); } catch (e) {}
try { chrome.commands.onCommand.addListener(function (c) { chrome.storage.local.set({ lastCommand: c }); }); } catch (e) {}
try { chrome.contextMenus.onClicked.addListener(function (i) { chrome.storage.local.set({ lastMenu: i.menuItemId }); }); } catch (e) {}
chrome.runtime.onMessage.addListener(function (m, s, reply) {
  if (m && m.type === 'apis') { reply(atlasProbeApis()); return; }
});
