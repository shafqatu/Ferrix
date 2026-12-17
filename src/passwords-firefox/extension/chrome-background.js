// Ferrix Passwords in a Chrome-type browser (Chrome, Edge, Brave or Chromium
// from the Ferrix Store): the extension's service worker. It runs the same
// background as Firefox's add-on (background.js), then what only these
// browsers need:
//
//  - The pages' scripts are registered while the helper is on, and taken off
//    when the person turns it off for this browser (Control Panel), so pages
//    then run nothing of Ferrix's. (Firefox's add-on has them in its manifest:
//    Firefox has no switch per browser.)
//  - While it's on, the browser's own "Save password?" is off (two offers for
//    one sign-in otherwise); when it's off, or the extension goes, it's back
//    as the person had it.
//  - Whenever no bridge is connected (turned off, or turned off a moment ago
//    and its bridge stopped), it asks again once a minute, so turning it on
//    or off takes effect within a minute without restarting the browser.
//    While a bridge is connected the minute's alarm does nothing.
//
// The bridge is reached through ferrix-browser-shim in the browser's sandbox
// and ferrix-browser-host outside it (src/browser-helpers/README.md).
"use strict";

const FERRIX_VERSION = chrome.runtime.getManifest().version;
const FERRIX_ALARM = "ferrix-helper";
const FERRIX_SECURE = ["https://*/*", "http://localhost/*", "http://*.localhost/*"];
// As in Firefox's manifest.json; the ids carry the version, so an updated extension registers its own
const FERRIX_SCRIPTS = [
  { id: "passkeys-page", matches: FERRIX_SECURE, js: ["passkeys-page.js"], world: "MAIN", allFrames: true, runAt: "document_start" },
  { id: "passkeys", matches: FERRIX_SECURE, js: ["passkeys.js"], allFrames: true, runAt: "document_start" },
  { id: "forms", matches: ["http://*/*", "https://*/*"], js: ["look.js", "forms.js", "panels.js", "content.js"], allFrames: true, runAt: "document_idle" }
].map((s) => ({ ...s, id: `${s.id}-${FERRIX_VERSION}`, persistAcrossSessions: true }));

async function ferrixScripts(on) {
  try {
    const now = (await chrome.scripting.getRegisteredContentScripts()).map((s) => s.id).sort();
    const wanted = on ? FERRIX_SCRIPTS.map((s) => s.id).sort() : [];
    if (now.join() === wanted.join()) return;
    if (now.length) await chrome.scripting.unregisterContentScripts();
    if (on) await chrome.scripting.registerContentScripts(FERRIX_SCRIPTS);
  } catch (e) { /* the next change of state tries again */ }
}

function ferrixBrowserSaving(ours) {
  const setting = chrome.privacy && chrome.privacy.services && chrome.privacy.services.passwordSavingEnabled;
  if (!setting) return;
  Promise.resolve(ours ? setting.set({ value: false }) : setting.clear({})).catch(() => {});
}

// background.js calls this when the bridge answers ("on"), when the person
// turned the helper off for this browser ("off"), or when it can't be
// reached ("lost": Ferrix's side is missing; nothing changes then)
globalThis.ferrixHelperState = (state) => {
  if (state === "on") {
    ferrixScripts(true);
    ferrixBrowserSaving(true);
    chrome.action.enable().catch(() => {});
    chrome.action.setTitle({ title: "Ferrix Passwords" }).catch(() => {});
  } else if (state === "off") {
    ferrixScripts(false);
    ferrixBrowserSaving(false);
    chrome.action.disable().catch(() => {});
    chrome.action.setTitle({ title: "Ferrix Passwords is turned off for this browser" }).catch(() => {});
  }
};

importScripts("look.js", "background.js");

// Once a minute (kept across service worker restarts; made only when missing,
// so a restart doesn't push it back)
chrome.alarms.get(FERRIX_ALARM).then((a) => a || chrome.alarms.create(FERRIX_ALARM, { periodInMinutes: 1 })).catch(() => {});
chrome.alarms.onAlarm.addListener((alarm) => {
  if (alarm.name === FERRIX_ALARM && !port) hello();
});
