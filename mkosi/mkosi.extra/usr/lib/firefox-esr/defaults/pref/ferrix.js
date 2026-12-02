// Ferrix: Firefox in the desktop's look and with private defaults.
// ferrix.cfg (next to the firefox-esr program, root-owned like it) loads
// /usr/share/ferrix/firefox/ferrix.css for Firefox's own window and follows
// the Ferrix theme. It is read whole (no obscuring) and needs no sandbox,
// since it is part of the system, not of anyone's profile.
pref("general.config.filename", "ferrix.cfg");
pref("general.config.obscure_value", 0);
pref("general.config.sandbox_enabled", false);

// The Ferrix title bar on top (drawn by the window frame plugin), tabs below
pref("browser.tabs.inTitlebar", 0);
// Firefox follows the theme's colours itself, not GTK's
pref("widget.gtk.native-context-menus", false);
