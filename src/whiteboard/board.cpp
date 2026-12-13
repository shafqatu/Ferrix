#include "board.h"
#include "mermaidboard.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtEndian>
#include <algorithm>
#include <cmath>

namespace Wb
{
namespace
{
constexpr int kUndoLimit = 200;
constexpr qint64 kMaxBoardFile = 512LL * 1024 * 1024;
constexpr int kMaxPictureSide = 4096;
constexpr int kScreenSide = 2048;

QString cleanName(QString name)
{
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    name.replace(QChar(0), QLatin1Char(' '));
    name = name.simplified();
    while (name.startsWith(QLatin1Char('.'))) name.remove(0, 1);
    if (name.size() > 120) name.truncate(120);
    return name;
}
}

Board::Board(QObject *parent) : QObject(parent)
{
    m_seedState = QRandomGenerator::global()->generate();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(1200);
    connect(&m_saveTimer, &QTimer::timeout, this, [this] { save(); });
    m_name = tr("Untitled board");
}

Board::~Board()
{
    if (m_autoSave && m_dirty) save();
}

QString Board::boardsFolder()
{
    QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath() + QStringLiteral("/Documents");
    return docs + QStringLiteral("/Boards");
}

QString Board::uniquePath(const QString &folder, const QString &name, const QString &ext)
{
    const QString base = cleanName(name).isEmpty() ? tr("Untitled board") : cleanName(name);
    QString path = folder + QLatin1Char('/') + base + QLatin1Char('.') + ext;
    for (int n = 2; QFileInfo::exists(path) && n < 10000; ++n)
        path = folder + QLatin1Char('/') + base + QStringLiteral(" %1.").arg(n) + ext;
    return path;
}

// ---- elements ------------------------------------------------------------------

void Board::reindex() const
{
    m_index.clear();
    for (int i = 0; i < m_elements.size(); ++i) m_index.insert(m_elements[i].id, i);
    m_indexStale = false;
}

int Board::indexOf(int id) const
{
    if (m_indexStale) reindex();
    return m_index.value(id, -1);
}

const Element *Board::find(int id) const
{
    const int i = indexOf(id);
    return i < 0 ? nullptr : &m_elements[i];
}

QList<int> Board::ids() const
{
    QList<int> out;
    for (const Element &e : m_elements) out << e.id;
    return out;
}

void Board::touched()
{
    m_dirty = true;
    m_stepChanged = true;
    ++m_revision;
    setSaveState(QStringLiteral("edited"));
    scheduleSave();
    // Told once per turn of the event loop, however many elements a drag changed
    if (!m_notifyPending) {
        m_notifyPending = true;
        QMetaObject::invokeMethod(this, [this] {
            m_notifyPending = false;
            emit changed();
        }, Qt::QueuedConnection);
    }
}

void Board::begin()
{
    if (m_depth++ == 0) {
        m_before = m_elements;
        m_stepChanged = false;
    }
}

void Board::commit()
{
    if (m_depth == 0) return;
    if (--m_depth > 0) return;
    const QString key = m_mergeKey;
    m_mergeKey.clear();
    if (!m_stepChanged) return;
    refresh();
    const bool merge = !key.isEmpty() && key == m_lastMergeKey && m_mergeClock.isValid() && m_mergeClock.elapsed() < 2500
                       && !m_undo.isEmpty() && m_redo.isEmpty();
    if (!merge) {
        m_undo << m_before;
        if (m_undo.size() > kUndoLimit) m_undo.removeFirst();
    }
    m_lastMergeKey = key;
    m_mergeClock.restart();
    m_redo.clear();
    m_before.clear();
    emit undoChanged();
    emit changed();
}

void Board::cancel()
{
    if (m_depth == 0) return;
    m_depth = 0;
    m_mergeKey.clear();
    if (!m_stepChanged) return;
    m_elements = m_before;
    m_before.clear();
    m_indexStale = true;
    ++m_revision;
    emit changed();
}

int Board::add(Element e, int index)
{
    const bool own = m_depth == 0;
    if (own) begin();
    e.id = m_nextId++;
    if (e.seed <= 1) e.seed = newSeed();
    e.rev = ++m_rev;
    if (!isBoxType(e.type)) fitBoxToPoints(e);
    if (index < 0 || index > m_elements.size()) m_elements << e;
    else m_elements.insert(index, e);
    m_indexStale = true;
    touched();
    if (own) commit();
    return e.id;
}

Element *Board::edit(int id)
{
    const int i = indexOf(id);
    if (i < 0) return nullptr;
    Element &e = m_elements[i];
    e.rev = ++m_rev;
    touched();
    return &e;
}

void Board::remove(const QList<int> &ids)
{
    if (ids.isEmpty()) return;
    const bool own = m_depth == 0;
    if (own) begin();
    const QSet<int> gone(ids.begin(), ids.end());
    const auto before = m_elements.size();
    m_elements.removeIf([&](const Element &e) { return gone.contains(e.id); });
    if (m_elements.size() != before) {
        m_indexStale = true;
        touched();
    }
    if (own) commit();
}

void Board::setElements(const QList<Element> &list)
{
    m_elements = list;
    m_indexStale = true;
    for (Element &e : m_elements) {
        m_nextId = std::max(m_nextId, e.id + 1);
        m_nextGroup = std::max(m_nextGroup, e.group + 1);
        e.rev = ++m_rev;
    }
    touched();
}

namespace
{
QList<Element> takeOut(QList<Element> &list, const QSet<int> &ids)
{
    QList<Element> out;
    for (int i = 0; i < list.size();) {
        if (ids.contains(list[i].id)) out << list.takeAt(i);
        else ++i;
    }
    return out;
}
}

void Board::toFront(const QList<int> &ids)
{
    const QList<Element> moved = takeOut(m_elements, QSet<int>(ids.begin(), ids.end()));
    if (moved.isEmpty()) return;
    m_elements << moved;
    m_indexStale = true;
    touched();
}

void Board::toBack(const QList<int> &ids)
{
    QList<Element> moved = takeOut(m_elements, QSet<int>(ids.begin(), ids.end()));
    if (moved.isEmpty()) return;
    // Frames stay under everything else
    int at = 0;
    for (const Element &e : moved)
        if (e.type == Type::Frame) m_elements.insert(at++, e);
    for (const Element &e : moved)
        if (e.type != Type::Frame) {
            while (at < m_elements.size() && m_elements[at].type == Type::Frame) ++at;
            m_elements.insert(at++, e);
        }
    m_indexStale = true;
    touched();
}

void Board::forward(const QList<int> &ids)
{
    const QSet<int> sel(ids.begin(), ids.end());
    bool any = false;
    for (int i = m_elements.size() - 2; i >= 0; --i)
        if (sel.contains(m_elements[i].id) && !sel.contains(m_elements[i + 1].id)) {
            m_elements.swapItemsAt(i, i + 1);
            any = true;
        }
    if (!any) return;
    m_indexStale = true;
    touched();
}

void Board::backward(const QList<int> &ids)
{
    const QSet<int> sel(ids.begin(), ids.end());
    bool any = false;
    for (int i = 1; i < m_elements.size(); ++i)
        if (sel.contains(m_elements[i].id) && !sel.contains(m_elements[i - 1].id)) {
            m_elements.swapItemsAt(i, i - 1);
            any = true;
        }
    if (!any) return;
    m_indexStale = true;
    touched();
}

void Board::refresh()
{
    if (m_indexStale) reindex();
    for (int i = 0; i < m_elements.size(); ++i) {
        Element &e = m_elements[i];
        if (e.parent && (e.parent == e.id || !m_index.contains(e.parent))) {
            e.parent = 0;
            e.rev = ++m_rev;
        }
        if (!isLinear(e.type) || e.points.size() < 2) continue;
        bool moved = false;
        auto follow = [&](Bind &b, QPointF &point, QPointF &normal) {
            if (!b.id) {
                if (!normal.isNull()) { normal = QPointF(); moved = true; }
                return;
            }
            const int t = m_index.value(b.id, -1);
            if (t < 0 || t == i || !canBind(m_elements[t].type)) {
                b = Bind();
                normal = QPointF();
                moved = true;
                return;
            }
            const Element &target = m_elements[t];
            // A file that only named the shape: the spot is where the end is now, from here on
            if (!b.placed()) {
                b.at = spotNear(target, point);
                moved = true;
            }
            const QPointF n = anchorNormal(target, b.at);
            const QPointF p = anchorPoint(target, b.at) + n * (4 + e.width / 2);
            if ((p - point).manhattanLength() > 0.01 || n != normal) {
                point = p;
                normal = n;
                moved = true;
            }
        };
        follow(e.start, e.points.first(), e.startNormal);
        follow(e.end, e.points.last(), e.endNormal);
        if (moved) {
            e.rev = ++m_rev;
            fitBoxToPoints(e);
        }
    }
    refreshJumps();
}

// Wire jumps: a line or arrow with jumps on hops over every line and arrow
// under it (earlier in the list) that it crosses
void Board::refreshJumps()
{
    bool any = false;
    for (const Element &e : m_elements) any = any || (e.jumps && isLinear(e.type)) || !e.hops.isEmpty();
    if (!any) return;
    QList<QList<QPointF>> paths(m_elements.size());
    QList<QRectF> reach(m_elements.size());
    for (int i = 0; i < m_elements.size(); ++i) {
        const Element &e = m_elements[i];
        if (!isLinear(e.type) || e.points.size() < 2) continue;
        paths[i] = linearPath(e, 24);
        reach[i] = QPolygonF(paths[i]).boundingRect().adjusted(-1, -1, 1, 1);
    }
    for (int i = 0; i < m_elements.size(); ++i) {
        Element &e = m_elements[i];
        QList<QPointF> spans;
        if (e.jumps && !paths[i].isEmpty()) {
            QList<QList<QPointF>> under;
            for (int j = 0; j < i; ++j)
                if (!paths[j].isEmpty() && reach[j].intersects(reach[i])) under << paths[j];
            spans = hopSpans(e, paths[i], under);
        }
        if (spans != e.hops) {
            e.hops = spans;
            e.rev = ++m_rev;
        }
    }
}

int Board::newGroupId() { return m_nextGroup++; }

quint32 Board::newSeed()
{
    // xorshift: any spread of numbers will do, kept clear of 0 and 1
    m_seedState ^= m_seedState << 13;
    m_seedState ^= m_seedState >> 17;
    m_seedState ^= m_seedState << 5;
    return (m_seedState % 2000000) + 2;
}

// ---- pictures --------------------------------------------------------------------

QString Board::addPicture(const QByteArray &bytes)
{
    QByteArray data = bytes;
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QByteArray format = reader.format();
    const QSize size = reader.size();
    if (!reader.canRead() || format.isEmpty()) return {};
    // Keep the file's own bytes when they're a common picture of sensible size
    const bool keep = (format == "png" || format == "jpeg" || format == "jpg" || format == "webp" || format == "gif")
                   && size.isValid() && std::max(size.width(), size.height()) <= kMaxPictureSide
                   && data.size() <= 16 * 1024 * 1024 && format != "gif";
    if (!keep) {
        reader.setAutoTransform(true);
        QImage image = reader.read();
        if (image.isNull()) return {};
        return addImage(image);
    }
    const QString id = QStringLiteral("p") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(16));
    if (!m_pictures.contains(id)) {
        Picture p;
        p.data = data;
        p.mime = format == "png" ? "image/png" : format == "webp" ? "image/webp" : "image/jpeg";
        p.size = size;
        // Pictures turned by their camera: read it the way it shows
        buffer.seek(0);
        QImageReader again(&buffer);
        again.setAutoTransform(true);
        if (again.transformation() & QImageIOHandler::TransformationRotate90) p.size.transpose();
        m_pictures.insert(id, p);
    }
    return id;
}

QString Board::addImage(const QImage &source)
{
    if (source.isNull()) return {};
    QImage image = source;
    if (std::max(image.width(), image.height()) > kMaxPictureSide)
        image = image.scaled(kMaxPictureSide, kMaxPictureSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray data;
    QBuffer buffer(&data);
    buffer.open(QIODevice::WriteOnly);
    const bool photo = !image.hasAlphaChannel() && image.width() * image.height() > 1500 * 1000;
    image.save(&buffer, photo ? "JPEG" : "PNG", photo ? 90 : -1);
    buffer.close();
    const QString id = QStringLiteral("p") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex().left(16));
    if (!m_pictures.contains(id)) {
        Picture p;
        p.data = data;
        p.mime = photo ? "image/jpeg" : "image/png";
        p.size = image.size();
        p.image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_pictures.insert(id, p);
    }
    return id;
}

const Board::Picture *Board::picture(const QString &id) const
{
    auto it = m_pictures.constFind(id);
    return it == m_pictures.constEnd() ? nullptr : &it.value();
}

QImage Board::pictureImage(const QString &id) const
{
    const Picture *p = picture(id);
    if (!p) return {};
    if (p->image.isNull()) {
        QByteArray data = p->data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        p->image = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return p->image;
}

QImage Board::screenImage(const QString &id) const
{
    const Picture *p = picture(id);
    if (!p) return {};
    if (p->screen.isNull()) {
        const QImage full = pictureImage(id);
        p->screen = std::max(full.width(), full.height()) > kScreenSide
            ? full.scaled(kScreenSide, kScreenSide, Qt::KeepAspectRatio, Qt::SmoothTransformation) : full;
    }
    return p->screen;
}

QSize Board::pictureSize(const QString &id) const
{
    const Picture *p = picture(id);
    return p ? p->size : QSize();
}

void Board::dropUnusedPictures()
{
    // Pictures stay while undo might bring them back; a fresh load starts clean
    QSet<QString> used;
    for (const Element &e : m_elements)
        if (!e.picture.isEmpty()) used.insert(e.picture);
    for (const auto &step : m_undo)
        for (const Element &e : step)
            if (!e.picture.isEmpty()) used.insert(e.picture);
    for (const auto &step : m_redo)
        for (const Element &e : step)
            if (!e.picture.isEmpty()) used.insert(e.picture);
    for (auto it = m_pictures.begin(); it != m_pictures.end();) {
        if (used.contains(it.key())) ++it;
        else it = m_pictures.erase(it);
    }
}

// ---- undo -------------------------------------------------------------------------

void Board::undo()
{
    if (m_undo.isEmpty() || m_depth) return;
    m_lastMergeKey.clear();
    m_redo << m_elements;
    m_elements = m_undo.takeLast();
    m_indexStale = true;
    refresh();
    m_dirty = true;
    ++m_revision;
    setSaveState(QStringLiteral("edited"));
    scheduleSave();
    emit undoChanged();
    emit changed();
    emit loaded();
}

void Board::redo()
{
    if (m_redo.isEmpty() || m_depth) return;
    m_lastMergeKey.clear();
    m_undo << m_elements;
    m_elements = m_redo.takeLast();
    m_indexStale = true;
    refresh();
    m_dirty = true;
    ++m_revision;
    setSaveState(QStringLiteral("edited"));
    scheduleSave();
    emit undoChanged();
    emit changed();
    emit loaded();
}

void Board::dropLastUndo()
{
    if (m_undo.isEmpty()) return;
    m_undo.removeLast();
    emit undoChanged();
}

// ---- geometry ----------------------------------------------------------------------

QRectF Board::contentBounds(const QSet<int> &only) const
{
    QRectF r;
    for (const Element &e : m_elements) {
        if (!only.isEmpty() && !only.contains(e.id)) continue;
        r = r.isNull() ? bounds(e) : r.united(bounds(e));
    }
    return r;
}

QList<int> Board::frameContents(int frameId) const
{
    const Element *f = find(frameId);
    QList<int> out;
    if (!f || f->type != Type::Frame) return out;
    for (const Element &e : m_elements) {
        if (e.type == Type::Frame) continue;
        if (f->box.contains(e.box.center())) out << e.id;
    }
    return out;
}

QList<int> Board::slides() const
{
    QList<const Element *> frames;
    for (const Element &e : m_elements)
        if (e.type == Type::Frame) frames << &e;
    std::stable_sort(frames.begin(), frames.end(), [](const Element *a, const Element *b) { return a->order < b->order; });
    QList<int> out;
    for (const Element *e : frames) out << e->id;
    return out;
}

QVariantList Board::frames() const
{
    QVariantList out;
    int n = 0;
    for (int id : slides()) {
        const Element *e = find(id);
        out << QVariantMap{{"id", id}, {"name", e->name}, {"order", e->order}, {"number", ++n}};
    }
    return out;
}

QList<int> Board::children(int id) const
{
    QList<int> out;
    if (!id) return out;
    for (const Element &e : m_elements)
        if (e.parent == id && e.id != id) out << e.id;
    return out;
}

QList<int> Board::descendants(int id) const
{
    QList<int> out, queue = children(id);
    QSet<int> seen{id};
    while (!queue.isEmpty()) {
        const int c = queue.takeFirst();
        if (seen.contains(c)) continue;
        seen.insert(c);
        out << c;
        queue << children(c);
    }
    return out;
}

int Board::mindRoot(int id) const
{
    int at = id;
    for (int guard = 0; guard < 1000; ++guard) {
        const Element *e = find(at);
        if (!e || !e->parent || !find(e->parent)) return at;
        at = e->parent;
    }
    return id;
}

int Board::mindLevel(int id) const
{
    int level = 0, at = id;
    for (int guard = 0; guard < 1000; ++guard) {
        const Element *e = find(at);
        if (!e || !e->parent || !find(e->parent)) return level;
        at = e->parent;
        ++level;
    }
    return level;
}

namespace
{
constexpr qreal kSiblingGap = 18;
qreal sideGap(int level) { return level <= 1 ? 96 : 64; }
}

qreal Board::subtreeHeight(int id, int level) const
{
    const Element *e = find(id);
    if (!e) return 0;
    const QList<int> kids = children(id);
    qreal sum = 0;
    for (int k : kids) sum += subtreeHeight(k, level + 1);
    if (!kids.isEmpty()) sum += kSiblingGap * (kids.size() - 1);
    return std::max(e->box.height(), sum);
}

void Board::layoutSide(int id, bool right, qreal x, qreal centreY, int level)
{
    Element *e = edit(id);
    if (!e) return;
    QRectF b = e->box;
    if (right) b.moveLeft(x);
    else b.moveRight(x);
    b.moveTop(centreY - b.height() / 2);
    e->box = b;
    const QList<int> kids = children(id);
    qreal total = 0;
    for (int k : kids) total += subtreeHeight(k, level + 1);
    total += kSiblingGap * std::max<qsizetype>(0, kids.size() - 1);
    qreal y = centreY - total / 2;
    for (int k : kids) {
        const qreal h = subtreeHeight(k, level + 1);
        layoutSide(k, right, right ? b.right() + sideGap(level + 1) : b.left() - sideGap(level + 1), y + h / 2, level + 1);
        y += h + kSiblingGap;
    }
}

void Board::layoutMind(int anyId)
{
    const int rootId = mindRoot(anyId);
    const Element *root = find(rootId);
    if (!root) return;
    const QRectF rb = root->box;
    QList<int> left, right;
    for (int k : children(rootId)) {
        const Element *c = find(k);
        (c->box.center().x() < rb.center().x() ? left : right) << k;
    }
    // Each side stacked top to bottom in the order they were added (their place in the list)
    for (bool isRight : {true, false}) {
        const QList<int> &side = isRight ? right : left;
        qreal total = 0;
        for (int k : side) total += subtreeHeight(k, 1);
        total += kSiblingGap * 2 * std::max<qsizetype>(0, side.size() - 1);
        qreal y = rb.center().y() - total / 2;
        for (int k : side) {
            const qreal h = subtreeHeight(k, 1);
            layoutSide(k, isRight, isRight ? rb.right() + sideGap(1) : rb.left() - sideGap(1), y + h / 2, 1);
            y += h + kSiblingGap * 2;
        }
    }
}

QString Board::labelOf(int id) const
{
    const Element *e = find(id);
    if (!e) return {};
    if (e->type == Type::Frame && !e->name.isEmpty()) return e->name;
    QString words = e->text.section(QLatin1Char('\n'), 0, 0).simplified();
    if (words.size() > 32) words = words.left(30) + QStringLiteral("…");
    return words.isEmpty() ? typeLabel(e->type) : words;
}

// ---- the file --------------------------------------------------------------------------

QByteArray Board::toJson(const QSet<int> &only, bool compact) const
{
    QJsonArray list;
    QSet<QString> pictures;
    for (const Element &e : m_elements) {
        if (!only.isEmpty() && !only.contains(e.id)) continue;
        list.append(Wb::toJson(e));
        if (!e.picture.isEmpty()) pictures.insert(e.picture);
    }
    QJsonObject pics;
    for (const QString &id : pictures) {
        const Picture *p = picture(id);
        if (!p) continue;
        pics.insert(id, QJsonObject{{"type", p->mime}, {"data", QString::fromLatin1(p->data.toBase64())}});
    }
    QJsonObject root{{"app", "Ferrix Whiteboard"}, {"name", m_name}, {"elements", list}, {"pictures", pics}};
    if (only.isEmpty() && !m_view.isEmpty()) root.insert("view", QJsonObject::fromVariantMap(m_view));
    QByteArray json = QJsonDocument(root).toJson(compact ? QJsonDocument::Compact : QJsonDocument::Indented);
    // "format" first, so the file's type can be told from its first bytes
    // (QJsonObject sorts its keys)
    json.insert(1, compact ? QByteArray("\"format\":\"ferrix-board\",\"version\":1,")
                           : QByteArray("\n    \"format\": \"ferrix-board\",\n    \"version\": 1,"));
    return json;
}

bool Board::fromJson(const QByteArray &json, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (!doc.isObject()) {
        if (error) *error = tr("This isn't a board file (%1).").arg(pe.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("ferrix-board")) {
        if (error) *error = tr("This isn't a Ferrix board.");
        return false;
    }
    if (root.value("version").toInt(1) > 1 && error)
        *error = tr("This board comes from a newer Whiteboard; some of it may not show.");
    QHash<QString, Picture> pictures;
    const QJsonObject pics = root.value("pictures").toObject();
    for (auto it = pics.begin(); it != pics.end(); ++it) {
        const QJsonObject p = it.value().toObject();
        Picture pic;
        pic.data = QByteArray::fromBase64(p.value("data").toString().toLatin1());
        pic.mime = p.value("type").toString();
        QBuffer buffer(&pic.data);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        pic.size = reader.size();
        if (!pic.size.isValid()) continue;
        if (reader.transformation() & QImageIOHandler::TransformationRotate90) pic.size.transpose();
        pictures.insert(it.key(), pic);
    }
    QList<Element> list;
    QSet<int> seen;
    int maxId = 0, maxGroup = 0;
    for (const QJsonValue &v : root.value("elements").toArray()) {
        Element e;
        if (!Wb::fromJson(v.toObject(), &e) || seen.contains(e.id)) continue;
        if (e.type == Type::Picture && !pictures.contains(e.picture)) continue;
        seen.insert(e.id);
        e.rev = ++m_rev;
        maxId = std::max(maxId, e.id);
        maxGroup = std::max(maxGroup, e.group);
        list << e;
    }
    m_elements = list;
    m_pictures = pictures;
    m_indexStale = true;
    m_nextId = maxId + 1;
    m_nextGroup = maxGroup + 1;
    m_undo.clear();
    m_redo.clear();
    m_depth = 0;
    m_view = root.value("view").toObject().toVariantMap();
    const QString name = cleanName(root.value("name").toString());
    if (!name.isEmpty()) m_name = name;
    refresh();
    ++m_revision;
    emit undoChanged();
    emit changed();
    emit loaded();
    return true;
}

QList<int> Board::paste(const QByteArray &json, QPointF offset, QPointF *centreOut)
{
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    const QJsonObject root = doc.object();
    if (root.value("format").toString() != QLatin1String("ferrix-board")) return {};
    QHash<QString, QString> pictureIds;
    const QJsonObject pics = root.value("pictures").toObject();
    for (auto it = pics.begin(); it != pics.end(); ++it) {
        const QString id = addPicture(QByteArray::fromBase64(it.value().toObject().value("data").toString().toLatin1()));
        if (!id.isEmpty()) pictureIds.insert(it.key(), id);
    }
    QList<Element> list;
    for (const QJsonValue &v : root.value("elements").toArray()) {
        Element e;
        if (!Wb::fromJson(v.toObject(), &e)) continue;
        if (e.type == Type::Picture) {
            if (!pictureIds.contains(e.picture)) continue;
            e.picture = pictureIds.value(e.picture);
        }
        list << e;
    }
    if (list.isEmpty()) return {};
    QHash<int, int> ids, groups;
    for (const Element &e : list) ids.insert(e.id, m_nextId++);
    for (const Element &e : list)
        if (e.group && !groups.contains(e.group)) groups.insert(e.group, newGroupId());
    const bool own = m_depth == 0;
    if (own) begin();
    QList<int> out;
    QRectF area;
    for (Element e : list) {
        e.id = ids.value(e.id);
        e.group = groups.value(e.group, 0);
        e.parent = ids.value(e.parent, 0);
        // A Mermaid diagram's shapes stay linked to it when it comes along; alone they're plain
        if (e.owner && ids.contains(e.owner)) e.owner = ids.value(e.owner);
        else if (e.owner) {
            e.owner = 0;
            e.key.clear();
        }
        if (e.type == Type::Mermaid) shiftDiagram(e, offset);
        if (e.start.id) e.start.id = ids.value(e.start.id, 0);
        if (e.end.id) e.end.id = ids.value(e.end.id, 0);
        e.box.translate(offset);
        for (QPointF &p : e.points)
            if (!isBoxType(e.type)) p += offset;
        e.seed = newSeed();
        e.rev = ++m_rev;
        if (!isBoxType(e.type)) fitBoxToPoints(e);
        area = area.isNull() ? e.box : area.united(e.box);
        // Frames go under everything
        if (e.type == Type::Frame) {
            int at = 0;
            while (at < m_elements.size() && m_elements[at].type == Type::Frame) ++at;
            m_elements.insert(at, e);
        } else {
            m_elements << e;
        }
        out << e.id;
    }
    m_indexStale = true;
    touched();
    refresh();
    if (own) commit();
    if (centreOut) *centreOut = area.center();
    return out;
}

QByteArray Board::boardInPng(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxBoardFile) return {};
    const QByteArray data = f.readAll();
    static const QByteArray signature("\x89PNG\r\n\x1a\n", 8);
    if (!data.startsWith(signature)) return {};
    const QByteArray keyword = pngKey().toLatin1() + '\0';
    qsizetype at = 8;
    while (at + 12 <= data.size()) {
        const quint32 length = qFromBigEndian<quint32>(data.constData() + at);
        const QByteArray type = data.mid(at + 4, 4);
        if (qsizetype(length) > data.size() - at - 12) break;
        if (type == "tEXt") {
            const QByteArray body = data.mid(at + 8, length);
            if (body.startsWith(keyword)) {
                const QByteArray packed = QByteArray::fromBase64(body.mid(keyword.size()));
                // qUncompress makes room for the size its first four bytes state, and those come
                // from the file: a board can't be bigger than a board file may be
                if (packed.size() <= 4 || qFromBigEndian<quint32>(packed.constData()) > kMaxBoardFile) return {};
                const QByteArray json = qUncompress(packed);
                if (!json.isEmpty()) return json;
            }
        }
        if (type == "IEND") break;
        at += 12 + length;
    }
    return {};
}

bool Board::open(const QString &path, QString *error)
{
    const QFileInfo info(path);
    if (!info.isFile()) {
        if (error) *error = tr("“%1” isn't there any more.").arg(info.fileName());
        return false;
    }
    if (info.size() > kMaxBoardFile) {
        if (error) *error = tr("“%1” is too big to open.").arg(info.fileName());
        return false;
    }
    const bool png = info.suffix().compare("png", Qt::CaseInsensitive) == 0;
    QByteArray json;
    if (png) {
        json = boardInPng(path);
        if (json.isEmpty()) {
            if (error) *error = tr("“%1” doesn't carry a board.").arg(info.fileName());
            return false;
        }
    } else {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            if (error) *error = tr("“%1” can't be read.").arg(info.fileName());
            return false;
        }
        json = f.readAll();
    }
    if (m_autoSave && m_dirty) save();
    m_saveTimer.stop();
    const QString oldName = m_name;
    m_name = info.completeBaseName();
    QString warning;
    if (!fromJson(json, &warning)) {
        m_name = oldName;
        if (error) *error = warning;
        return false;
    }
    if (error) *error = warning;
    // A picture's board becomes a board of its own in Boards; the picture stays as it is
    m_fromPicture = png;
    if (!png) m_name = info.completeBaseName();
    m_path = png ? QString() : info.absoluteFilePath();
    m_dirty = png;
    setSaveState(png ? QStringLiteral("edited") : QStringLiteral("saved"));
    if (png) scheduleSave();
    emit nameChanged();
    emit pathChanged();
    return true;
}

void Board::startNew(const QString &name)
{
    if (m_autoSave && m_dirty) save();
    m_saveTimer.stop();
    m_elements.clear();
    m_pictures.clear();
    m_undo.clear();
    m_redo.clear();
    m_depth = 0;
    m_indexStale = true;
    m_nextId = 1;
    m_nextGroup = 1;
    m_view.clear();
    m_path.clear();
    m_fromPicture = false;
    m_name = cleanName(name).isEmpty() ? tr("Untitled board") : cleanName(name);
    m_dirty = false;
    ++m_revision;
    setSaveState(QStringLiteral("new"));
    emit nameChanged();
    emit pathChanged();
    emit undoChanged();
    emit changed();
    emit loaded();
}

bool Board::save()
{
    m_saveTimer.stop();
    if (!m_dirty && !m_path.isEmpty()) return true;
    if (m_path.isEmpty() && m_elements.isEmpty()) {
        m_dirty = false;
        setSaveState(QStringLiteral("new"));
        return true;
    }
    if (m_path.isEmpty()) {
        QDir().mkpath(boardsFolder());
        m_path = uniquePath(boardsFolder(), m_name, extension());
        m_name = QFileInfo(m_path).completeBaseName();
        emit nameChanged();
        emit pathChanged();
    }
    setSaveState(QStringLiteral("saving"));
    if (m_depth == 0) dropUnusedPictures();
    QSaveFile f(m_path);
    if (!f.open(QIODevice::WriteOnly) || f.write(toJson()) < 0 || !f.commit()) {
        setSaveState(QStringLiteral("error"), f.errorString());
        return false;
    }
    m_dirty = false;
    m_fromPicture = false;
    setSaveState(QStringLiteral("saved"));
    return true;
}

bool Board::rename(const QString &wanted)
{
    const QString name = cleanName(wanted);
    if (name.isEmpty() || name == m_name) return !name.isEmpty();
    if (!m_path.isEmpty()) {
        const QFileInfo info(m_path);
        const QString target = uniquePath(info.absolutePath(), name, info.suffix().isEmpty() ? extension() : info.suffix());
        if (QFileInfo::exists(m_path) && !QFile::rename(m_path, target)) {
            setSaveState(m_saveState, tr("“%1” couldn't be renamed.").arg(info.fileName()));
            return false;
        }
        m_path = target;
        m_name = QFileInfo(target).completeBaseName();
        emit pathChanged();
    } else {
        m_name = name;
    }
    emit nameChanged();
    if (m_dirty) scheduleSave();
    return true;
}

void Board::scheduleSave()
{
    if (m_autoSave) m_saveTimer.start();
}

void Board::setSaveState(const QString &state, const QString &error)
{
    if (m_saveState == state && m_saveError == error) return;
    m_saveState = state;
    m_saveError = error;
    emit saveStateChanged();
}
}
