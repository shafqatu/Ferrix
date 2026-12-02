#pragma once
// Where Mail keeps passwords and sign-in tokens: never in mail.json.
// The Secret Service (the desktop's keyring) when one runs on the session
// bus; otherwise a private file (~/.local/share/ferrix/mail/secrets.json,
// 0600 in a 0700 folder). One small interface, so either can be swapped.
#include <QByteArray>
#include <QString>

#include <memory>

namespace mail
{
class SecretStore
{
  public:
    virtual ~SecretStore() = default;
    virtual QString kind() const = 0;              // keyring or file
    /** Where secrets are kept, in words for account settings. */
    virtual QString description() const = 0;
    virtual bool write(const QString &account, const QString &key, const QByteArray &secret) = 0;
    virtual QByteArray read(const QString &account, const QString &key) = 0;
    virtual void removeAccount(const QString &account) = 0;

    /** The store in use here (chosen once). Safe to call from any thread. */
    static SecretStore &instance();
};

bool secretServiceAvailable();
std::unique_ptr<SecretStore> makeFileSecretStore(const QString &path);
std::unique_ptr<SecretStore> makeKeyringSecretStore();
QString defaultSecretsFile();
}
