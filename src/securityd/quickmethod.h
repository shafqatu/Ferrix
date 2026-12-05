// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// What the finger broker (fingerbroker.h) needs from the reader's side
// (fingers.h): the broker decides where and when a finger may be used; this
// only checks the person in front of it and says what happened.
#include <QObject>
#include <QString>

class QuickMethod : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
    /** "finger" (what the screens draw: the ring and "Touch the reader"). */
    virtual QString kind() const = 0;
    /**
     * Why this person can't use it now, or "" when they can: "none" (nothing
     * set up), "reader" (no reader, or not the one it was set up on),
     * "busy" (in use for setting up).
     */
    virtual QString unavailable(const QString &user) const = 0;
    /** What identifies the hardware now ("" when there's none): a change pauses fingers. */
    virtual QString hardware() const = 0;
    /** Start checking this person; the answer comes as one of the signals. */
    virtual void start(const QString &user) = 0;
    /** Stop whatever check runs; no signal follows. */
    virtual void stop() = 0;

signals:
    /** Not an answer yet: the touch was too short, off-centre… ("retry"). */
    void progress(const QString &state);
    /** It's them. `detail` names what matched (a finger's id), for "last used". */
    void matched(const QString &detail);
    /** Not them: counts as a miss. The check has stopped. */
    void missed();
    /** Can't check (the reader went away, an error): the password only. */
    void failed(const QString &why);
    /** Set-up or hardware changed (someone's fingers, the reader). */
    void changed(const QString &user);
};
