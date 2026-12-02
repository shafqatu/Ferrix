// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "identity.h"
#include "remote.h"
#include "snitch.h"
#include "traffic.h"

#include <QDBusContext>
#include <QDBusMessage>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTimer>

#include <functional>

// Ferrix's security service, on the system bus as org.ferrix.Security.
//
// - Answers OpenSnitch's engine: apps that came with Ferrix go online without
//   a question at the Standard level; anything else is asked about in the
//   session of the person running it (the shell draws the question, see
//   src/shell/security.cpp) and the answer becomes a rule file in
//   /etc/opensnitchd/rules (500-ferrix-*), which the engine reloads.
// - Notices when an allowed app's file changes and asks again.
// - Keeps the switches: the level (Standard or Strict), Block all network,
//   Quiet mode, the blocklists.
// - Asks when an app wants to accept connections, and opens its port in the
//   firewall on the networks you allowed.
// - Counts what each app sent and received, for Network Monitor.
// - Remote access: remote login and remote desktop (remote.h).
//
// Every method checks the caller with polkit (org.ferrix.security.policy).
// People see only their own apps and the system's.
class Service : public QObject, protected QDBusContext, public snitch::Handler
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ferrix.Security1")

public:
    explicit Service(QObject *parent = nullptr);
    ~Service() override;
    bool start();
    void stop();

    // snitch::Handler, called on gRPC's threads
    std::future<snitch::Verdict> ask(const snitch::Connection &c) override;
    void events(std::vector<snitch::Event> events) override;
    void engineSeen(const QString &version) override;

public slots:
    QString Status();
    void SetLevel(const QString &level);
    void SetOffline(bool on);
    void SetQuiet(uint minutes);
    void Answer(const QString &id, const QString &json);
    QString Questions();
    QString Monitor(const QString &range);
    QString Later();
    void DecideLater(const QString &id, const QString &verdict);
    QString Apps();
    void SetAppRule(const QString &key, const QString &verdict);
    void SetSiteRule(const QString &key, const QString &host, const QString &verdict);
    QString Blocklists();
    void SetBlocklist(const QString &id, bool on);
    QString Activity();
    void ClearHistory();
    // Remote access (Control Panel > Sharing)
    QString Remote();
    void SetRemoteLogin(bool on, const QString &choices);
    void SetRemoteDesktop(bool on, const QString &choices);
    void KeepRemoteOn(const QString &which);
    void DisconnectRemote(const QString &session);
    // The network the computer is on now: {id, name, trusted}; trusting it
    // needs the administrator, not trusting it doesn't
    QString Network();
    void SetTrusted(bool on);

signals:
    // A question for the person with this uid (json's "uid"); the shell shows it
    void Ask(const QString &id, const QString &json);
    void AskDone(const QString &id);
    void Changed();

private slots:
    void usbPresence(uint id, uint event, uint target, const QString &rule, const QMap<QString, QString> &attributes);
    void usbPolicy(uint id, uint oldTarget, uint newTarget, const QString &rule, uint ruleId, const QMap<QString, QString> &attributes);

private:
    using Promise = std::shared_ptr<std::promise<snitch::Verdict>>;
    struct Question {
        QString id, kind;          // out | in | changed
        Identity who;
        snitch::Connection c;      // outgoing questions
        QString proto;             // incoming: tcp | udp
        quint16 port = 0;
        QJsonObject json;
        std::vector<Promise> waiters;
        QTimer *timer = nullptr;
    };
    struct LaterItem {
        QString id, note;
        Identity who;
        snitch::Connection c;
        int tries = 0;
        qint64 first = 0;
    };
    struct Listener {
        QString proto;
        quint16 port = 0;
        uint pid = 0;
        Identity who;
    };

    // Asking
    void handleAsk(const snitch::Connection &c, const Promise &p);
    void openQuestion(Question q, const Promise &p);
    void finish(const QString &id, const QString &action);
    // Rules (rule files the engine reads)
    QJsonArray matcher(const Identity &who) const;
    void writeRule(const QString &name, const QString &action, bool enabled, const QJsonArray &ops, const QJsonObject &meta);
    QList<QJsonObject> ferrixRules() const;
    void decide(const Identity &who, const snitch::Connection &c, const QString &verdict, const QString &scope, const QString &duration);
    void checkChangedApps();
    void dropEndedRules();
    void applyLevel();
    void applyBlocklists();
    // Incoming connections
    void scanListeners();
    QPair<QString, QString> currentNetwork() const;   // id, name
    // Bits
    void authorize(const QString &action, const std::function<void()> &then, bool interactive = false);
    // The same, where then() can still refuse: "" or why not (the caller's error)
    void authorizeWhy(const QString &action, const std::function<QString()> &then, bool interactive = false);
    uint callerUid() const;
    void log(const QString &kind, const QString &text);
    void loadState();
    void saveState();
    bool quietOn() const;

    snitch::Server m_server{this};
    Identities m_ids;
    Traffic m_traffic;
    RemoteAccess m_remote{this};
    QHash<QString, Question> m_questions;
    QHash<QString, QString> m_openFor;      // who.key|site|uid → question id
    QList<LaterItem> m_later;
    QJsonArray m_activity;
    QJsonArray m_incoming;                  // allowed or refused listeners: {key, uid, proto, port, verdict, networks}
    QHash<QString, Listener> m_listeners;   // proto|port → the app listening
    QSet<QString> m_askedListeners;
    QList<quint16> m_openTcp, m_openUdp;
    QString m_level = QStringLiteral("standard");
    bool m_offline = false;
    qint64 m_quietUntil = 0;                // 0 off; -1 until turned off
    QJsonObject m_blocklists;               // id → on
    QString m_engineVersion;
    qint64 m_engineSeen = 0;
    qint64 m_blockedIn = -1;
    bool m_firewallOn = false;
    QTimer m_tick;
    int m_ticks = 0;
};
