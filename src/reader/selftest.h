#pragma once
#include <QString>

/** ferrix-reader --selftest DIR: headless checks; pictures of the results in DIR. 0 = all passed. */
int runSelftest(const QString &dir);
