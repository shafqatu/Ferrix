#pragma once
/*
 * The Chrome-type browsers Ferrix's helpers (Ferrix Passwords and Ferrix
 * Downloads) work in: Flathub's packages, told apart by their app ids (the
 * name= in [Application] of the /.flatpak-info Flatpak gives each sandbox).
 * Shared by ferrix-browser-host (which lets only these through the socket),
 * Ferrix Downloads (which takes hand-overs only from these) and, as a copy,
 * ferrix-browser-helpers.in. Firefox ESR is Ferrix's own and has its own
 * add-ons (src/passwords-firefox, src/downloads-firefox).
 */
#include <string.h>

struct ferrix_browser
{
    const char *id;       /* Flatpak app id */
    const char *config;   /* its folder under $XDG_CONFIG_HOME (~/.var/app/<id>/config in the sandbox) */
};

static const struct ferrix_browser ferrix_browsers[] = {
    {"org.chromium.Chromium", "chromium"},
    {"com.google.Chrome", "google-chrome"},
    {"com.microsoft.Edge", "microsoft-edge"},
    {"com.brave.Browser", "BraveSoftware/Brave-Browser"},
};

static inline const struct ferrix_browser *ferrix_browser_find(const char *id)
{
    for (size_t i = 0; i < sizeof ferrix_browsers / sizeof ferrix_browsers[0]; ++i)
        if (strcmp(ferrix_browsers[i].id, id) == 0) return &ferrix_browsers[i];
    return NULL;
}
