#include "secure.h"

#include <openssl/crypto.h>

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>

namespace keyring
{
namespace
{
// Our own small locked pool for keys and passwords. OpenSSL's secure heap
// would do, but once it is set up OpenSSL's Argon2 takes its 64 MiB work
// area from it too and fails; so that one stays off (OpenSSL then wipes its
// own key copies on free, it just doesn't lock them) and SecureBytes uses
// this: 2 MiB between two guard pages, locked into RAM, left out of core
// dumps, handed out in 32-byte granules (first fit). What doesn't fit (a
// very long note) comes from the ordinary heap and is wiped all the same.
constexpr size_t kPoolSize = 2 * 1024 * 1024;
constexpr size_t kGranule = 32;

struct Pool
{
    unsigned char *base = nullptr;
    std::vector<quint32> runs;   // at a run's first granule: its length in granules; 0 = free
    std::vector<bool> used;
    std::mutex mutex;
} s_pool;

void *poolAlloc(size_t size)
{
    std::lock_guard<std::mutex> lock(s_pool.mutex);
    if (!s_pool.base || size == 0) return nullptr;
    const size_t need = (size + kGranule - 1) / kGranule, total = kPoolSize / kGranule;
    size_t run = 0;
    for (size_t i = 0; i < total; ++i) {
        run = s_pool.used[i] ? 0 : run + 1;
        if (run == need) {
            const size_t start = i + 1 - need;
            for (size_t j = start; j <= i; ++j) s_pool.used[j] = true;
            s_pool.runs[start] = quint32(need);
            void *p = s_pool.base + start * kGranule;
            std::memset(p, 0, need * kGranule);
            return p;
        }
    }
    return nullptr;
}

bool poolFree(void *p)
{
    std::lock_guard<std::mutex> lock(s_pool.mutex);
    auto *c = static_cast<unsigned char *>(p);
    if (!s_pool.base || c < s_pool.base || c >= s_pool.base + kPoolSize) return false;
    const size_t start = size_t(c - s_pool.base) / kGranule, n = s_pool.runs[start];
    OPENSSL_cleanse(c, n * kGranule);
    for (size_t j = start; j < start + n; ++j) s_pool.used[j] = false;
    s_pool.runs[start] = 0;
    return true;
}

void *secureAlloc(size_t size)
{
    if (void *p = poolAlloc(size)) return p;
    return std::calloc(1, size);
}

void secureFree(void *p, size_t size)
{
    if (!p) return;
    if (poolFree(p)) return;
    OPENSSL_cleanse(p, size);
    std::free(p);
}
}

bool hardenProcess()
{
    // Not dumpable: no core files, and the user's other processes can't
    // ptrace this one or open /proc/PID/mem (the kernel checks this flag).
    ::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);
    const rlimit none{0, 0};
    ::setrlimit(RLIMIT_CORE, &none);
    std::lock_guard<std::mutex> lock(s_pool.mutex);
    if (s_pool.base) return true;
    const size_t page = size_t(::sysconf(_SC_PAGESIZE));
    void *area = ::mmap(nullptr, kPoolSize + 2 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (area == MAP_FAILED) return false;
    auto *bytes = static_cast<unsigned char *>(area);
    // Guard pages: running off either end faults instead of reading neighbours.
    ::mprotect(bytes, page, PROT_NONE);
    ::mprotect(bytes + page + kPoolSize, page, PROT_NONE);
    s_pool.base = bytes + page;
    s_pool.runs.assign(kPoolSize / kGranule, 0);
    s_pool.used.assign(kPoolSize / kGranule, false);
    ::madvise(s_pool.base, kPoolSize, MADV_DONTDUMP);
    ::madvise(s_pool.base, kPoolSize, MADV_DONTFORK);
    return ::mlock(s_pool.base, kPoolSize) == 0;
}

void wipe(QByteArray &bytes)
{
    if (bytes.isEmpty()) return;
    // data() detaches, so a shared copy elsewhere is left alone: the caller
    // owns this one.
    OPENSSL_cleanse(bytes.data(), size_t(bytes.size()));
    bytes.clear();
}

void wipe(QString &text)
{
    if (text.isEmpty()) return;
    OPENSSL_cleanse(text.data(), size_t(text.size()) * sizeof(QChar));
    text.clear();
}

SecureBytes::SecureBytes(size_t size)
{
    if (size == 0) return;
    m_data = static_cast<unsigned char *>(secureAlloc(size));
    if (m_data) m_size = m_capacity = size;
}

SecureBytes::SecureBytes(const void *data, size_t size) : SecureBytes(size)
{
    if (m_data && size) std::memcpy(m_data, data, size);
}

SecureBytes SecureBytes::take(QByteArray &source)
{
    SecureBytes out(source.constData(), size_t(source.size()));
    wipe(source);
    return out;
}

SecureBytes SecureBytes::fromUtf8(QString &source)
{
    QByteArray utf8 = source.toUtf8();
    wipe(source);
    return take(utf8);
}

SecureBytes::~SecureBytes() { clear(); }

SecureBytes::SecureBytes(SecureBytes &&other) noexcept : m_data(other.m_data), m_size(other.m_size), m_capacity(other.m_capacity)
{
    other.m_data = nullptr;
    other.m_size = other.m_capacity = 0;
}

SecureBytes &SecureBytes::operator=(SecureBytes &&other) noexcept
{
    if (this != &other) {
        clear();
        m_data = other.m_data;
        m_size = other.m_size;
        m_capacity = other.m_capacity;
        other.m_data = nullptr;
        other.m_size = other.m_capacity = 0;
    }
    return *this;
}

SecureBytes SecureBytes::copy() const { return SecureBytes(m_data, m_size); }

void SecureBytes::truncate(size_t size)
{
    if (size >= m_size) return;
    OPENSSL_cleanse(m_data + size, m_size - size);
    m_size = size;
}

void SecureBytes::clear()
{
    secureFree(m_data, m_capacity);
    m_data = nullptr;
    m_size = m_capacity = 0;
}

bool SecureBytes::equals(const SecureBytes &other) const
{
    if (m_size != other.m_size) return false;
    if (m_size == 0) return true;
    return CRYPTO_memcmp(m_data, other.m_data, m_size) == 0;
}

QByteArray SecureBytes::toByteArray() const
{
    return m_size ? QByteArray(reinterpret_cast<const char *>(m_data), qsizetype(m_size)) : QByteArray();
}
}
