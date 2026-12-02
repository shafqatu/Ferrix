// The Secret Service side of SecretStore, through libsecret. Kept in its own
// file: GLib's headers must come before Qt's (Qt defines "signals").
#include <libsecret/secret.h>

#include "secrets.h"

#include <QMutex>
#include <QObject>

namespace mail
{
namespace
{
const SecretSchema *schema()
{
    static const SecretSchema s = {
        "org.ferrix.Mail", SECRET_SCHEMA_NONE,
        {{"account", SECRET_SCHEMA_ATTRIBUTE_STRING}, {"key", SECRET_SCHEMA_ATTRIBUTE_STRING}, {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING}},
        0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    return &s;
}

class KeyringSecretStore : public SecretStore
{
  public:
    QString kind() const override { return QStringLiteral("keyring"); }
    QString description() const override
    {
        return QObject::tr("The system keyring (Secret Service), locked with your login.");
    }
    bool write(const QString &account, const QString &key, const QByteArray &secret) override
    {
        QMutexLocker lock(&m_mutex);
        GError *error = nullptr;
        const QByteArray label = ("Ferrix Mail: " + account + " " + key).toUtf8();
        const gboolean ok = secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.constData(), secret.constData(),
                                                       nullptr, &error, "account", account.toUtf8().constData(),
                                                       "key", key.toUtf8().constData(), nullptr);
        if (error) g_error_free(error);
        return ok;
    }
    QByteArray read(const QString &account, const QString &key) override
    {
        QMutexLocker lock(&m_mutex);
        GError *error = nullptr;
        gchar *value = secret_password_lookup_sync(schema(), nullptr, &error, "account", account.toUtf8().constData(),
                                                   "key", key.toUtf8().constData(), nullptr);
        if (error) g_error_free(error);
        if (!value) return {};
        const QByteArray out(value);
        secret_password_free(value);
        return out;
    }
    void removeAccount(const QString &account) override
    {
        QMutexLocker lock(&m_mutex);
        GError *error = nullptr;
        secret_password_clear_sync(schema(), nullptr, &error, "account", account.toUtf8().constData(), nullptr);
        if (error) g_error_free(error);
    }

  private:
    QMutex m_mutex;
};
}

std::unique_ptr<SecretStore> makeKeyringSecretStore() { return std::make_unique<KeyringSecretStore>(); }
}
