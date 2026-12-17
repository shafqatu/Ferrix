#pragma once
// Switches that only test builds have (cmake -DFERRIX_KEYRING_TEST_HOOKS=ON):
// FERRIX_KEYRING_TEST=1 with FERRIX_KEYRING_KDF=fast, _GRACE_SECONDS,
// _PROMPTER, _TEST_SPEAKER and _TEST_FERRIX_DIR (a folder of the tester's
// that counts as Ferrix's programs' place, callers.h). The installed keyring
// is built without them and never reads them: anything that can set the
// person's environment (environment.d, `systemctl --user set-environment`)
// could otherwise swap the prompt program for one that captures the login
// password, weaken the key derivation, or make its own folder Ferrix's.
#include <QtGlobal>

inline bool keyringTestMode()
{
#ifdef FERRIX_KEYRING_TEST_HOOKS
    return qEnvironmentVariable("FERRIX_KEYRING_TEST") == QLatin1String("1");
#else
    return false;
#endif
}
