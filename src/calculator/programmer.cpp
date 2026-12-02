#include "programmer.h"

#include <QCoreApplication>

namespace
{
QString tr(const char *text) { return QCoreApplication::translate("Calculator", text); }

QString group(const QString &digits, int size, QChar sep)
{
    QString out;
    const qsizetype n = digits.size();
    for (qsizetype i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % size == 0) out += sep;
        out += digits[i];
    }
    return out;
}
} // namespace

Programmer::Programmer(QObject *parent) : QObject(parent) {}

qint64 Programmer::asSigned(quint64 v) const
{
    v &= mask();
    if (m_bits < 64 && (v >> (m_bits - 1)) & 1) return qint64(v | ~mask());
    return qint64(v);
}

QString Programmer::format(int base, bool grouped, quint64 value) const
{
    value &= mask();
    if (base == 10) {
        const QString s = m_signed ? QString::number(asSigned(value)) : QString::number(value);
        if (!grouped) return s;
        const bool negative = s.startsWith(u'-');
        const QString digits = negative ? s.mid(1) : s;
        return (negative ? QStringLiteral("−") : QString()) + (digits.size() >= 5 ? group(digits, 3, u',') : digits);
    }
    QString s = QString::number(value, base).toUpper();
    if (!grouped) return s;
    if (base == 2) {
        // Whole nibbles: 1011 0110
        while (s.size() % 4) s.prepend(u'0');
        return group(s, 4, u' ');
    }
    if (base == 16 && s.size() > 4) return group(s, 4, u' ');
    return s;
}

QVariantList Programmer::bitList() const
{
    QVariantList out;
    for (int i = 0; i < m_bits; ++i) out << bool((m_value >> i) & 1);
    return out;
}

QString Programmer::pending() const
{
    if (m_op.isEmpty()) return {};
    return format(m_base, true, m_left) + u' ' + m_op + QStringLiteral(" …");
}

void Programmer::setValue(quint64 v)
{
    m_value = v & mask();
    m_input = format(m_base, false);
    m_error.clear();
    emit changed();
}

void Programmer::setBits(int bits)
{
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64) return;
    if (bits == m_bits) return;
    // Keep the number's value when it still fits (sign-extend a negative one)
    const qint64 was = m_signed ? asSigned(m_value) : qint64(m_value);
    m_bits = bits;
    m_left &= mask();
    setValue(quint64(was));
}

void Programmer::setSigned(bool on)
{
    if (on == m_signed) return;
    m_signed = on;
    setValue(m_value);
}

void Programmer::setBase(int base)
{
    if (base != 2 && base != 8 && base != 10 && base != 16) return;
    if (base == m_base) return;
    m_base = base;
    setValue(m_value);
}

bool Programmer::setInput(const QString &text)
{
    m_input = text;
    QString s = text.trimmed().remove(u' ').remove(u'_').remove(u',');
    s.replace(QChar(0x2212), u'-');
    if (s.isEmpty()) {
        m_error.clear();
        emit changed();
        return true;
    }
    bool negative = false;
    if (s.startsWith(u'-')) {
        negative = true;
        s = s.mid(1);
    }
    const QString lower = s.toLower();
    int base = m_base;
    if (lower.startsWith(QStringLiteral("0x"))) { base = 16; s = s.mid(2); }
    else if (lower.startsWith(QStringLiteral("0b")) && m_base != 16) { base = 2; s = s.mid(2); }
    else if (lower.startsWith(QStringLiteral("0o"))) { base = 8; s = s.mid(2); }
    bool ok = false;
    const quint64 v = s.toULongLong(&ok, base);
    if (!ok) {
        m_error = tr("Not a number in base %1").arg(base);
        emit changed();
        return false;
    }
    const bool fits = m_bits >= 64 ? true : (negative ? v <= (quint64(1) << (m_bits - 1)) : v <= mask());
    if (!fits) {
        m_error = tr("Too big for %1 bits").arg(m_bits);
        emit changed();
        return false;
    }
    m_value = (negative ? quint64(0) - v : v) & mask();
    m_error.clear();
    emit changed();
    return true;
}

void Programmer::toggleBit(int index)
{
    if (index < 0 || index >= m_bits) return;
    setValue(m_value ^ (quint64(1) << index));
}

quint64 Programmer::apply(quint64 a, const QString &op, quint64 b) const
{
    a &= mask();
    b &= mask();
    if (op == QLatin1String("AND")) return a & b;
    if (op == QLatin1String("OR")) return a | b;
    if (op == QLatin1String("XOR")) return a ^ b;
    const quint64 n = b;
    if (op == QLatin1String("<<")) return n >= quint64(m_bits) ? 0 : (a << n) & mask();
    if (op == QLatin1String(">>")) {
        if (m_signed) {
            const qint64 s = asSigned(a);
            return quint64(n >= quint64(m_bits) ? (s < 0 ? -1 : 0) : (s >> n)) & mask();
        }
        return n >= quint64(m_bits) ? 0 : a >> n;
    }
    return b;
}

void Programmer::operate(const QString &op)
{
    if (!m_error.isEmpty()) return;
    if (op == QLatin1String("NOT")) {
        setValue(~m_value);
        return;
    }
    // Finish what was waiting first: 5 AND 3 OR … works left to right
    if (!m_op.isEmpty()) m_value = apply(m_left, m_op, m_value);
    if (op == QLatin1String("=")) {
        m_op.clear();
        setValue(m_value);
        return;
    }
    m_left = m_value & mask();
    m_op = op;
    m_input.clear();
    emit changed();
}

void Programmer::clear()
{
    m_op.clear();
    m_left = 0;
    setValue(0);
}
