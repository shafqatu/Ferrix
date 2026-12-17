// Ferrix Downloads in a Chrome-type browser (Chrome, Edge, Brave or Chromium
// from the Ferrix Store): the extension's service worker. It runs the same
// background as Firefox's add-on (background.js), then what only these
// browsers need:
//
//  - The panel's "Keep in …" names this browser.
//  - While the person has the helper turned off for this browser (Control
//    Panel), the toolbar button is greyed and nothing is handed over.
//    Whenever no bridge is connected it asks again once a minute, so turning
//    it on or off takes effect within a minute without restarting the
//    browser. While a bridge is connected the minute's alarm does nothing.
//
// The bridge is reached through ferrix-browser-shim in the browser's sandbox
// and ferrix-browser-host outside it (src/browser-helpers/README.md).
"use strict";

const FERRIX_ALARM = "ferrix-helper";

// The browser's name, from its own brands (navigator.userAgentData): the
// four Ferrix's helpers work in, or "the browser"
globalThis.ferrixBrowserName = (() => {
  const data = typeof navigator === "object" && navigator.userAgentData;
  const brands = data && Array.isArray(data.brands) ? data.brands.map((b) => b && b.brand) : [];
  for (const name of ["Microsoft Edge", "Google Chrome", "Brave", "Chromium"]) if (brands.includes(name)) return name;
  return "the browser";
})();

// background.js calls this when the bridge answers ("on"), when the person
// turned the helper off for this browser ("off"), or when it can't be
// reached ("lost": Ferrix's side is missing; nothing changes then)
globalThis.ferrixHelperState = (state) => {
  if (state === "on") {
    chrome.action.enable().catch(() => {});
    chrome.action.setTitle({ title: "Ferrix Downloads" }).catch(() => {});
  } else if (state === "off") {
    chrome.action.disable().catch(() => {});
    chrome.action.setTitle({ title: "Ferrix Downloads is turned off for this browser" }).catch(() => {});
  }
};

importScripts("look.js", "checksum.js", "background.js");

// Once a minute (kept across service worker restarts; made only when missing,
// so a restart doesn't push it back)
chrome.alarms.get(FERRIX_ALARM).then((a) => a || chrome.alarms.create(FERRIX_ALARM, { periodInMinutes: 1 })).catch(() => {});
chrome.alarms.onAlarm.addListener((alarm) => {
  if (alarm.name === FERRIX_ALARM && !port) hello();
});
