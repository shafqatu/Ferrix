#pragma once
// What a log message means, in plain words: a small set of rules for the
// messages people meet most. Anything else gets an honest general line.
#include <QString>

namespace console
{
QString explain(const QString &source, const QString &message, int priority);
/** What a signal that stopped a program means. */
QString signalMeaning(int signal);
QString signalName(int signal);
}
