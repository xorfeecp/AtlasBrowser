// Which chrome.* functions exist in this context (existence only; the harness tests behaviour separately).
var ATLAS_API_LIST = ['action.setBadgeText', 'action.getBadgeText', 'action.setPopup', 'action.getPopup', 'action.onClicked',
  'action.openPopup', 'alarms.create', 'bookmarks.getTree', 'commands.getAll', 'commands.onCommand', 'contextMenus.create',
  'cookies.get', 'declarativeNetRequest.updateDynamicRules', 'declarativeNetRequest.getEnabledRulesets', 'downloads.download',
  'history.search', 'i18n.getMessage', 'identity.getAuthToken', 'idle.queryState', 'management.getAll', 'notifications.create',
  'offscreen.createDocument', 'permissions.contains', 'runtime.sendMessage', 'runtime.connect', 'scripting.executeScript',
  'search.query', 'sessions.getRecentlyClosed', 'sidePanel.setOptions', 'sidePanel.open', 'storage.local', 'storage.sync',
  'storage.session', 'tabGroups.query', 'tabs.query', 'tabs.create', 'tabs.sendMessage', 'topSites.get', 'tts.speak',
  'webNavigation.onCompleted', 'webRequest.onBeforeRequest', 'windows.getAll'];
function atlasProbeApis() {
  var out = {};
  ATLAS_API_LIST.forEach(function (p) {
    var parts = p.split('.');
    try { out[p] = !!(self.chrome && chrome[parts[0]] && chrome[parts[0]][parts[1]]); } catch (e) { out[p] = false; }
  });
  return out;
}
