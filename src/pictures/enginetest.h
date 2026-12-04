#pragma once
#include <QString>

namespace Pictures
{
// Checks of the editing engine without a screen: made-up pictures (and the
// samples in /var/tmp/fp-samples, when there), every step measured, before and
// after pictures written to `dir`. Prints PASS/FAIL lines; returns the failures.
int runEngineSelfTest(const QString &dir);
}
