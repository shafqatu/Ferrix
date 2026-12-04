#pragma once
#include <QString>

namespace Rec
{
// ferrix-recorder --selftest DIR: checks without a microphone; 0 when all pass
int runSelfTest(const QString &folder);
}
