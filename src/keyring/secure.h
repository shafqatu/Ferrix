#pragma once
// Secret bytes in memory. Keys, and passwords while they are being checked,
// live in a small pool of our own: locked into RAM (never swapped), left out
// of core dumps, between guard pages, and wiped when freed. Whatever passes
// through Qt types (QByteArray, QString, D-Bus messages) is wiped with wipe()
// as soon as it is no longer needed; Qt may have made copies we can't reach,
// so that part is best effort, and the process itself is closed to the user's
// other programs (hardenProcess) so they can't read its memory.
#include <QByteArray>
#include <QString>

#include <cstddef>

namespace keyring
{
/**
 * Call first in main(): no core dumps, not ptrace-able or readable through
 * /proc by the user's other processes, and the locked pool set up.
 * Returns false when the pool couldn't be locked into RAM.
 */
bool hardenProcess();

/** Overwrite the contents (best effort: Qt may hold other copies). */
void wipe(QByteArray &bytes);
void wipe(QString &text);

class SecureBytes
{
  public:
    SecureBytes() = default;
    explicit SecureBytes(size_t size);                 // zero-filled
    SecureBytes(const void *data, size_t size);
    /** Takes the bytes and wipes the source. */
    static SecureBytes take(QByteArray &source);
    static SecureBytes fromUtf8(QString &source);      // wipes the source too
    ~SecureBytes();
    SecureBytes(SecureBytes &&other) noexcept;
    SecureBytes &operator=(SecureBytes &&other) noexcept;
    SecureBytes(const SecureBytes &) = delete;
    SecureBytes &operator=(const SecureBytes &) = delete;

    SecureBytes copy() const;
    unsigned char *data() { return m_data; }
    const unsigned char *data() const { return m_data; }
    const char *chars() const { return reinterpret_cast<const char *>(m_data); }
    size_t size() const { return m_size; }
    bool isEmpty() const { return m_size == 0; }
    /** Shrink without moving (the tail is wiped). */
    void truncate(size_t size);
    void clear();
    /** Constant-time comparison. */
    bool equals(const SecureBytes &other) const;
    /** A plain copy for Qt APIs: the caller wipes it. */
    QByteArray toByteArray() const;

  private:
    unsigned char *m_data = nullptr;
    size_t m_size = 0;
    size_t m_capacity = 0;   // what was allocated (truncate() keeps it)
};
}
