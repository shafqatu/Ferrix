#pragma once
// Switches that only test builds have (cmake -DFERRIX_KEYRING_TEST_HOOKS=ON):
// FERRIX_KEYRING_TEST=1 with FERRIX_KEYRING_KDF=fast, _GRACE_SECONDS and
// _PROMPTER. The installed keyring is built without them and never reads
// them: anything that can set the person's environment (environment.d,
// `systemctl --user set-environment`) could otherwise swap the prompt program
// for one that captures the login password, or weaken the key derivation.
#include <QtGlobal>

inline bool keyringTestMode()
{
#ifdef FERRIX_KEYRING_TEST_HOOKS
    return qEnvironmentVariable("FERRIX_KEYRING_TEST") == QLatin1String("1");
#else
    return false;
#endif
}
