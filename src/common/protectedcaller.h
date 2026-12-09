#pragma once
// Is the sender of a D-Bus call Ferrix's kernel-protected shell or lock
// screen, run by the sender's own user? (src/capture/trust.hpp, "Kernel-
// protected desktop programs".) Asks the bus for the sender's credentials,
// with its pidfd when the bus hands one out (ProcessFD), so a pid reused in
// between doesn't pass. Build with src/capture/trust.cpp.
#include "../capture/trust.hpp"

class QDBusConnection;
class QDBusMessage;

namespace ferrix
{
bool callerIsProtected(const QDBusConnection &bus, const QDBusMessage &call, ferrix_trust::protected_program program);
}
