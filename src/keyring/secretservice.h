#pragma once
// The freedesktop Secret Service (org.freedesktop.secrets) on the session
// bus, as libsecret and every other client expect it:
// https://specifications.freedesktop.org/secret-service-spec/latest/
//
//   /org/freedesktop/secrets                       Service
//   /org/freedesktop/secrets/collection/<id>       Collection (login, passwords, apps' own)
//   /org/freedesktop/secrets/collection/<id>/<id>  Item
//   /org/freedesktop/secrets/aliases/<alias>       the collection an alias names ("default" → login)
//   /org/freedesktop/secrets/session/<n>           Session ("plain" or DH + AES-128-CBC)
//   /org/freedesktop/secrets/prompt/<n>            Prompt (shows one of our prompts)
//
// The object tree is served by one QDBusVirtualObject, so every call sees
// who is calling: "Locked" is answered for the caller (an item another
// program saved is locked for you until you're allowed to read it; a
// passwords item is locked unless you have grace), and Unlock turns that
// into the prompts. While the login keyring is locked nothing about its
// items can be read, not even their attributes, so SearchItems answers with
// a stand-in item per search; once Unlock has opened the keyring the
// stand-in stands for the first matching item. libsecret's lookup (search,
// unlock, read) works unchanged that way, and the files never need
// attribute hashes in the clear.
#include "broker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QDBusVirtualObject>
#include <QHash>
#include <QMap>

#include <memory>

namespace keyring
{
struct SecretStruct
{
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};
using StringMap = QMap<QString, QString>;
using SecretMap = QMap<QDBusObjectPath, SecretStruct>;
QDBusArgument &operator<<(QDBusArgument &arg, const SecretStruct &s);
const QDBusArgument &operator>>(const QDBusArgument &arg, SecretStruct &s);
void registerSecretTypes();

class SecretService : public QDBusVirtualObject
{
    Q_OBJECT

  public:
    static inline const QString kRoot = QStringLiteral("/org/freedesktop/secrets");

    SecretService(Broker &broker, const QDBusConnection &bus, QObject *parent = nullptr);
    ~SecretService() override;
    bool registerObject();

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

  private:
    enum class Kind { None, Service, Collection, Item, Session, Prompt };
    struct Target
    {
        Kind kind = Kind::None;
        QString cid, iid, id;
        bool placeholder = false;   // iid is a stand-in for a search made while locked
    };
    struct Session
    {
        QString owner;
        bool dh = false;
        std::shared_ptr<SecureBytes> key;   // the AES key of a DH session
    };
    struct PromptObject
    {
        QString owner;
        QString resultType;   // "ao" or "o": what Completed carries
        std::function<void(std::function<void(bool, const QVariant &)>)> run;
        bool started = false;
    };
    struct Placeholder
    {
        QString owner, cid;
        StringMap attributes;
        qint64 until = 0;
    };

    Target parse(const QString &path) const;
    QString collectionPath(const QString &cid) const;
    QString itemPath(const QString &cid, const QString &iid) const;
    Caller caller(const QDBusMessage &m);
    void watch(const QString &busName);
    void nameGone(const QString &busName);

    // what the caller may see
    bool collectionLocked(const Caller &c, const QString &cid) const;
    bool itemLocked(const Caller &c, const Target &t);
    /** A stand-in resolved to the item it stands for ("" while it can't be). */
    QString resolve(const Target &t) const;
    QList<QDBusObjectPath> itemsOf(const QString &cid) const;
    QStringList matching(const QString &cid, const StringMap &attributes) const;
    QString placeholderFor(const Caller &c, const QString &cid, const StringMap &attributes);

    // interfaces
    void service(const QDBusMessage &m, const Caller &c);
    void collection(const QDBusMessage &m, const Caller &c, const Target &t);
    void item(const QDBusMessage &m, const Caller &c, const Target &t);
    void properties(const QDBusMessage &m, const Caller &c, const Target &t);
    QVariantMap propertiesOf(const Caller &c, const Target &t, QString *iface);
    void unlock(const QDBusMessage &m, const Caller &c, const QList<QDBusObjectPath> &objects);
    void createItem(const QDBusMessage &m, const Caller &c, const Target &t);

    // secrets on the wire
    bool decode(const Caller &c, const SecretStruct &s, SecureBytes *out, QString *error) const;
    bool encode(const QString &sessionPath, const SecureBytes &plain, const QString &contentType, SecretStruct *out) const;

    QString newPrompt(const QString &owner, const QString &resultType,
                      std::function<void(std::function<void(bool, const QVariant &)>)> run);
    void reply(const QDBusMessage &m, const QVariantList &args = {});
    void error(const QDBusMessage &m, const QString &name, const QString &text);
    void signal(const QString &path, const QString &iface, const QString &name, const QVariantList &args);
    void propertiesChanged(const QString &path, const QString &iface, const QVariantMap &changed);

    Broker &m_broker;
    Keyring &m_keyring;
    QDBusConnection m_bus;
    QDBusServiceWatcher m_watcher;
    QHash<QString, Session> m_sessions;
    QHash<QString, PromptObject> m_prompts;
    QHash<QString, Placeholder> m_placeholders;
    QHash<QString, QPair<Caller, qint64>> m_callerCache;
    int m_next = 1;
};
}

Q_DECLARE_METATYPE(keyring::SecretStruct)
