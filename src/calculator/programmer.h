#pragma once
// The Programmer tab: one whole number seen in hex, decimal, octal and
// binary, its bits to flip, a word size (8, 16, 32 or 64 bits), signed or
// unsigned, and AND, OR, XOR, NOT and shifts. Done in C++ on 64-bit integers
// (QML's numbers can't hold 64 bits exactly).
#include <QObject>
#include <QQmlEngine>
#include <QVariantList>

class Programmer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int bits READ bits WRITE setBits NOTIFY changed)
    Q_PROPERTY(bool isSigned READ isSigned WRITE setSigned NOTIFY changed)
    Q_PROPERTY(int base READ base WRITE setBase NOTIFY changed)          // what you type in: 16, 10, 8 or 2
    Q_PROPERTY(QString hex READ hex NOTIFY changed)
    Q_PROPERTY(QString dec READ dec NOTIFY changed)
    Q_PROPERTY(QString oct READ oct NOTIFY changed)
    Q_PROPERTY(QString bin READ bin NOTIFY changed)
    Q_PROPERTY(QVariantList bitList READ bitList NOTIFY changed)         // [bool], bit 0 first
    Q_PROPERTY(QString input READ input NOTIFY changed)                  // the value as typed, in the input base
    Q_PROPERTY(QString pending READ pending NOTIFY changed)              // "B6 AND …"
    Q_PROPERTY(QString error READ error NOTIFY changed)

  public:
    explicit Programmer(QObject *parent = nullptr);

    int bits() const { return m_bits; }
    void setBits(int bits);
    bool isSigned() const { return m_signed; }
    void setSigned(bool on);
    int base() const { return m_base; }
    void setBase(int base);
    QString hex() const { return format(16, true); }
    QString dec() const { return format(10, true); }
    QString oct() const { return format(8, true); }
    QString bin() const { return format(2, true); }
    QVariantList bitList() const;
    QString input() const { return m_input; }
    QString pending() const;
    QString error() const { return m_error; }

    /** Reads what was typed, in the input base; false (and error) if it isn't a number that fits. */
    Q_INVOKABLE bool setInput(const QString &text);
    Q_INVOKABLE void toggleBit(int index);
    /** AND, OR, XOR, << and >> wait for the next value; NOT works at once; = finishes. */
    Q_INVOKABLE void operate(const QString &op);
    Q_INVOKABLE void clear();

  signals:
    void changed();

  private:
    quint64 mask() const { return m_bits >= 64 ? ~quint64(0) : (quint64(1) << m_bits) - 1; }
    qint64 asSigned(quint64 v) const;
    QString format(int base, bool grouped, quint64 value) const;
    QString format(int base, bool grouped) const { return format(base, grouped, m_value); }
    quint64 apply(quint64 a, const QString &op, quint64 b) const;
    void setValue(quint64 v);

    quint64 m_value = 0, m_left = 0;
    QString m_op;
    int m_bits = 32, m_base = 16;
    bool m_signed = false;
    QString m_input = QStringLiteral("0"), m_error;
};
