#pragma once
// Welcome's side of the window: the disk's encryption and its recovery key
// (through the root helper), USB sticks to save the key on, the rules for an
// account name, the formats shown as samples, a keyboard change (Welcome
// starts again with the new keyboard), and finishing: the PIN (Strict, on a
// disk the security chip unlocks) or the start-up password (an encrypted disk
// without the chip), then the account made and everything chosen set, then
// the person logged in (greetd, through src/greeter's Greeter).
//
//   pkexec /usr/libexec/ferrix/ferrix-welcome-helper disk-status | set-pin | set-password | make-recovery-key | finish
//
// The helper (src/admin/welcome-helper.cpp) runs only for the ferrix-welcome
// user greetd runs Welcome as, and only while nobody has an account here.
// For pictures there's a demo (--demo): an encrypted disk with a security
// chip, a made-up recovery key, a USB stick, and finishing that only
// pretends; --disk plain shows a disk without encryption (the USB stick, the
// development image), --disk nochip an encrypted one without a security
// chip. FERRIX_WELCOME_HELPER names a program run in place of pkexec and the
// helper (a wrapper around a test build, say).
#include <QObject>
#include <QSize>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QProcess;

class Welcome : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Welcome)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QString startStep READ startStep CONSTANT)          // --step, for pictures
    Q_PROPERTY(QSize size READ size CONSTANT)                      // --size, for pictures of the whole screen
    // Started by greetd (it hands over GREETD_SOCK): full screen, logs the person in at the end
    Q_PROPERTY(bool session READ session CONSTANT)
    // {known, encrypted, tpm, chip, hasPin, hasPassword, emptyKey, hasRecoveryKey, error} (ferrix-disk-helper status)
    Q_PROPERTY(QVariantMap disk READ disk NOTIFY diskChanged)
    Q_PROPERTY(QString recoveryKey READ recoveryKey NOTIFY keyChanged)
    Q_PROPERTY(bool keyBusy READ keyBusy NOTIFY keyChanged)
    Q_PROPERTY(QString keyError READ keyError NOTIFY keyChanged)
    // USB sticks to save the key on: [{id, label, size}]; saving: "", "saving", "saved", "error"
    Q_PROPERTY(QVariantList sticks READ sticks NOTIFY sticksChanged)
    Q_PROPERTY(QString stickState READ stickState NOTIFY sticksChanged)
    Q_PROPERTY(QString stickMessage READ stickMessage NOTIFY sticksChanged)
    // Finishing: "", "pin", "account", "ready" (made; the window logs in next); error says why it stopped
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QStringList notes READ notes NOTIFY stateChanged)   // what didn't take, but needn't stop anyone
    // What Welcome was doing before it started again with a new keyboard: {step, choices}
    Q_PROPERTY(QVariantMap resumed READ resumed CONSTANT)
    // The keyboard this session types with: {layout, variant}
    Q_PROPERTY(QVariantMap keyboardNow READ keyboardNow CONSTANT)
    // {computer, version}
    Q_PROPERTY(QVariantMap facts READ facts CONSTANT)
    // Ferrix for Mac: what the Mac said (/run/ferrix-mac/host.json, src/mac/macd.h):
    // {connected, language, region, keyboard {layout, variant}, timeZone, dark}; {} elsewhere.
    // It may come a moment after Welcome starts (the Mac app connects then)
    Q_PROPERTY(QVariantMap mac READ mac NOTIFY macChanged)

  public:
    explicit Welcome(QObject *parent = nullptr);

    /** Before the window: --demo, --step, --disk encrypted|plain, --size WxH. */
    static void configure(bool demo, const QString &step, const QString &disk, const QSize &size);

    bool demo() const;
    QString startStep() const;
    QSize size() const;
    bool session() const;
    QVariantMap disk() const { return m_disk; }
    QString recoveryKey() const { return m_key; }
    bool keyBusy() const { return m_keyBusy; }
    QString keyError() const { return m_keyError; }
    QVariantList sticks() const { return m_sticks; }
    QString stickState() const { return m_stickState; }
    QString stickMessage() const { return m_stickMessage; }
    QString state() const { return m_state; }
    QString error() const { return m_error; }
    QStringList notes() const { return m_notes; }
    QVariantMap resumed() const { return m_resumed; }
    QVariantMap keyboardNow() const;
    QVariantMap facts() const { return m_facts; }

    /** "Alex Lee" → "alex" */
    Q_INVOKABLE QString userNameFor(const QString &fullName) const;
    /** "" when NAME can be an account name, else why not */
    Q_INVOKABLE QString checkUserName(const QString &name) const;
    /** A region's formats, written out, at the time in ZONE: {date, time, number, money, weekStart} */
    Q_INVOKABLE QVariantMap samplesFor(const QString &locale, const QString &zone) const;

    Q_INVOKABLE void refreshDisk();
    /** Makes the recovery key (once; it replaces any earlier one) */
    Q_INVOKABLE void makeRecoveryKey();
    Q_INVOKABLE void refreshSticks();
    Q_INVOKABLE void saveKeyToStick(const QString &id);
    /** Saves where Welcome is (no password or PIN) and starts it again with this keyboard */
    Q_INVOKABLE void restartWithKeyboard(const QString &layout, const QString &variant, const QString &step, const QVariantMap &choices);
    /** The PIN (Strict on an encrypted disk), then the account and every choice */
    Q_INVOKABLE void finish(const QVariantMap &choices, const QString &password, const QString &pin);
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void powerOff();

  signals:
    void diskChanged();
    void keyChanged();
    void sticksChanged();
    void stateChanged();
    void macChanged();

  public:
    QVariantMap mac() const { return m_mac; }

  private:
    void readMac();
    QVariantMap m_mac;
    class QFileSystemWatcher *m_macWatch = nullptr;
    QProcess *helper(const QStringList &args);
    void setState(const QString &state, const QString &error = {});
    void finishAccount(const QVariantMap &choices, const QString &password);
    QString drawPicture(const QVariantMap &choices) const;
    void readFacts();
    QVariantMap m_disk;
    QString m_diskSecret;      // the PIN or start-up password set on the disk (only while Welcome runs)
    QString m_key, m_keyError;
    bool m_keyBusy = false;
    QVariantList m_sticks;
    QString m_stickState, m_stickMessage;
    QString m_state, m_error;
    QStringList m_notes;
    QVariantMap m_resumed, m_facts;
};
