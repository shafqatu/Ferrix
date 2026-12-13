// The part of language.cpp for programs without windows (services, agents,
// helpers: src/CMakeLists.txt, FERRIX_WINDOWLESS): their words in the
// person's language, without the window libraries
#include "language.h"

#include <QCoreApplication>

static void ferrixLanguageCore()
{
    ferrix::language::start();
}
Q_COREAPP_STARTUP_FUNCTION(ferrixLanguageCore)
