#include "doccore.h"

#include <poppler-qt6.h>

namespace
{
QMutex s_lock;
QHash<int, std::weak_ptr<DocCore>> s_cores;
int s_next = 1;
}

namespace cores
{
int add(const std::shared_ptr<DocCore> &core)
{
    QMutexLocker l(&s_lock);
    const int id = s_next++;
    s_cores.insert(id, core);
    return id;
}

std::shared_ptr<DocCore> get(int id)
{
    QMutexLocker l(&s_lock);
    return s_cores.value(id).lock();
}

void remove(int id)
{
    QMutexLocker l(&s_lock);
    s_cores.remove(id);
}
}
