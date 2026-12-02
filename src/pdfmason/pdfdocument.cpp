#include "pdfdocument.h"
#include "doccore.h"
#include "pageprovider.h"
#include "pdfops.h"

#include <poppler-annotation.h>
#include <poppler-converter.h>
#include <poppler-form.h>
#include <poppler-link.h>
#include <poppler-qt6.h>

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QLocale>
#include <QPainter>
#include <QPointer>
#include <QSaveFile>
#include <QTextStream>
#include <QThreadPool>
#include <QUuid>

namespace
{
QString s_author;
const QString kRedactPrefix = QStringLiteral("pdfmason-redact-");
constexpr int kUndoLimit = 200;

QString newId(const QString &prefix = QStringLiteral("pdfmason-"))
{
    return prefix + QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString hex(const QColor &c) { return c.isValid() && c.alpha() > 0 ? c.name(QColor::HexRgb).toUpper() : QString(); }

QVariantMap rectMap(const QRectF &r) { return {{"x", r.x()}, {"y", r.y()}, {"w", r.width()}, {"h", r.height()}}; }
QRectF rectFrom(const QVariantMap &m) { return QRectF(m.value("x").toReal(), m.value("y").toReal(), m.value("w").toReal(), m.value("h").toReal()); }

QVariantMap ok() { return {{"ok", true}}; }
QVariantMap fail(const QString &error) { return {{"ok", false}, {"error", error}}; }

bool isImageFile(const QString &path)
{
    static const QStringList kinds{"png", "jpg", "jpeg", "webp", "bmp", "gif", "tif", "tiff"};
    return kinds.contains(QFileInfo(path).suffix().toLower());
}

QList<int> intList(const QVariantList &list)
{
    QList<int> out;
    for (const QVariant &v : list) out << v.toInt();
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

QString label(const QString &type)
{
    static const QHash<QString, const char *> names{
        {"ink", QT_TRANSLATE_NOOP("PdfDocument", "Drawing")},      {"rect", QT_TRANSLATE_NOOP("PdfDocument", "Rectangle")},
        {"oval", QT_TRANSLATE_NOOP("PdfDocument", "Oval")},        {"line", QT_TRANSLATE_NOOP("PdfDocument", "Line")},
        {"arrow", QT_TRANSLATE_NOOP("PdfDocument", "Arrow")},      {"highlight", QT_TRANSLATE_NOOP("PdfDocument", "Highlight")},
        {"underline", QT_TRANSLATE_NOOP("PdfDocument", "Underline")}, {"strike", QT_TRANSLATE_NOOP("PdfDocument", "Strikethrough")},
        {"squiggly", QT_TRANSLATE_NOOP("PdfDocument", "Squiggle")}, {"note", QT_TRANSLATE_NOOP("PdfDocument", "Note")},
        {"text", QT_TRANSLATE_NOOP("PdfDocument", "Text box")},    {"stamp", QT_TRANSLATE_NOOP("PdfDocument", "Stamp")},
        {"redact", QT_TRANSLATE_NOOP("PdfDocument", "Redaction")}, {"other", QT_TRANSLATE_NOOP("PdfDocument", "Annotation")}};
    return QCoreApplication::translate("PdfDocument", names.value(type, names.value("other")));
}

QVector<QPointF> pointsFrom(const QVariantList &flat)
{
    QVector<QPointF> pts;
    for (int i = 0; i + 1 < flat.size(); i += 2) pts << QPointF(flat[i].toReal(), flat[i + 1].toReal());
    return pts;
}

QVariantList flatFrom(const QVector<QPointF> &pts)
{
    QVariantList flat;
    for (const QPointF &p : pts) flat << p.x() << p.y();
    return flat;
}

// The smallest box around points (which may all be on one line).
QRectF boundsOf(const QVector<QPointF> &pts)
{
    if (pts.isEmpty()) return {};
    qreal x1 = pts[0].x(), y1 = pts[0].y(), x2 = x1, y2 = y1;
    for (const QPointF &p : pts) {
        x1 = qMin(x1, p.x()); y1 = qMin(y1, p.y());
        x2 = qMax(x2, p.x()); y2 = qMax(y2, p.y());
    }
    return QRectF(QPointF(x1, y1), QPointF(x2, y2));
}

// Map a point from one box to another (moving and resizing).
QPointF mapPoint(const QPointF &p, const QRectF &from, const QRectF &to)
{
    const qreal sx = from.width() > 1e-6 ? to.width() / from.width() : 1;
    const qreal sy = from.height() > 1e-6 ? to.height() / from.height() : 1;
    return QPointF(to.x() + (p.x() - from.x()) * sx, to.y() + (p.y() - from.y()) * sy);
}
}

PdfDocument::PdfDocument(QObject *parent)
    : QObject(parent), m_core(std::make_shared<DocCore>()), m_findToken(std::make_shared<std::atomic<int>>(0))
{
    m_id = cores::add(m_core);
}

PdfDocument::~PdfDocument()
{
    ++*m_findToken;
    cores::remove(m_id);
    PageProvider::forget(m_id);
}

void PdfDocument::setAuthorName(const QString &name) { s_author = name; }

QString PdfDocument::name() const
{
    if (m_path.isEmpty()) return tr("Untitled.pdf");
    return QFileInfo(m_path).fileName();
}

bool PdfDocument::modified() const { return m_dirtyNew || m_cleanDepth != m_undo.size(); }
QString PdfDocument::undoLabel() const { return m_undo.isEmpty() ? QString() : m_undo.constLast().label; }
QString PdfDocument::redoLabel() const { return m_redo.isEmpty() ? QString() : m_redo.constLast().label; }

void PdfDocument::setStatus(const QString &status, const QString &error)
{
    m_status = status;
    m_error = error;
    emit statusChanged();
}

// ---- opening ---------------------------------------------------------------------

bool PdfDocument::load(const QString &path)
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    if (isImageFile(abs)) {
        const QFileInfo info(abs);
        return loadImages({abs}, info.dir().filePath(info.completeBaseName() + ".pdf"));
    }
    if (!QFileInfo(abs).isFile()) {
        m_path = abs;
        emit pathChanged();
        setStatus("error", tr("“%1” isn't there any more.").arg(QFileInfo(abs).fileName()));
        return false;
    }
    m_path = abs;
    m_untitled = false;
    emit pathChanged();
    std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(abs);
    if (!doc) {
        setStatus("error", tr("“%1” isn't a PDF PDFMason can open.").arg(QFileInfo(abs).fileName()));
        return false;
    }
    if (doc->isLocked()) {
        QMutexLocker l(&m_core->mutex);
        m_core->doc = std::move(doc);
        l.unlock();
        setStatus("password");
        return false;
    }
    return adopt(std::move(doc));
}

bool PdfDocument::unlock(const QString &password)
{
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc) return false;
    const QByteArray pw = password.toUtf8();
    m_core->doc->unlock(pw, pw);
    if (m_core->doc->isLocked()) return false;
    m_password = pw;
    std::unique_ptr<Poppler::Document> doc = std::move(m_core->doc);
    l.unlock();
    return adopt(std::move(doc));
}

bool PdfDocument::adopt(std::unique_ptr<Poppler::Document> doc)
{
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    doc->setRenderHint(Poppler::Document::ThinLineShape);
    doc->setPaperColor(Qt::white);
    {
        QMutexLocker l(&m_core->mutex);
        m_core->doc = std::move(doc);
    }
    afterOpen();
    return true;
}

void PdfDocument::afterOpen()
{
    m_words.clear();
    m_annots.clear();
    PageProvider::forget(m_id);
    ensureNames();
    readLayout();
    ++m_layoutRev;
    ++m_revision;
    setStatus("ok");
    emit layoutChanged();
    emit revisionChanged();
    emit modifiedChanged();
}

bool PdfDocument::loadBytes(const QByteArray &bytes, const QString &suggestedPath, bool untitled)
{
    std::unique_ptr<Poppler::Document> doc = Poppler::Document::loadFromData(bytes);
    if (!doc || doc->isLocked()) {
        setStatus("error", tr("The new PDF couldn't be read."));
        return false;
    }
    m_path = suggestedPath;
    m_untitled = untitled;
    m_dirtyNew = untitled;
    emit pathChanged();
    return adopt(std::move(doc));
}

bool PdfDocument::reloadBytes(const QByteArray &bytes)
{
    std::unique_ptr<Poppler::Document> doc = Poppler::Document::loadFromData(bytes, m_password, m_password);
    if (!doc || doc->isLocked()) return false;
    doc->setRenderHint(Poppler::Document::Antialiasing);
    doc->setRenderHint(Poppler::Document::TextAntialiasing);
    doc->setRenderHint(Poppler::Document::ThinLineShape);
    doc->setPaperColor(Qt::white);
    {
        QMutexLocker l(&m_core->mutex);
        m_core->doc = std::move(doc);
    }
    m_words.clear();
    m_annots.clear();
    m_pendingAppearances.clear();
    PageProvider::forget(m_id);
    ensureNames();
    readLayout();
    ++m_layoutRev;
    ++m_revision;
    emit layoutChanged();
    emit revisionChanged();
    return true;
}

bool PdfDocument::loadImages(const QStringList &paths, const QString &suggestedPath)
{
    QString error;
    const QByteArray bytes = pdfops::fromImages(paths, &error);
    if (bytes.isEmpty()) {
        m_path = suggestedPath;
        emit pathChanged();
        setStatus("error", error.isEmpty() ? tr("No pictures to make a PDF from.") : error);
        return false;
    }
    return loadBytes(bytes, suggestedPath, true);
}

bool PdfDocument::loadCombination(const QVariantList &sources, const QString &suggestedPath)
{
    QList<QByteArray> parts;
    QStringList pictures;
    auto flushPictures = [&] {
        if (pictures.isEmpty()) return;
        parts << pdfops::fromImages(pictures, nullptr);
        pictures.clear();
    };
    for (const QVariant &v : sources) {
        if (auto *other = qobject_cast<PdfDocument *>(v.value<QObject *>())) {
            flushPictures();
            parts << other->currentBytes();
            continue;
        }
        const QString path = v.toString();
        if (isImageFile(path)) { pictures << path; continue; }
        flushPictures();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            setStatus("error", tr("“%1” couldn't be read.").arg(QFileInfo(path).fileName()));
            return false;
        }
        parts << f.readAll();
    }
    flushPictures();
    parts.removeAll(QByteArray());
    const pdfops::Result r = pdfops::combine(parts);
    if (!r.ok()) {
        m_path = suggestedPath;
        emit pathChanged();
        setStatus("error", r.error);
        return false;
    }
    return loadBytes(r.bytes, suggestedPath, true);
}

QByteArray PdfDocument::currentBytes()
{
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc) return {};
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    std::unique_ptr<Poppler::PDFConverter> conv = m_core->doc->pdfConverter();
    conv->setOutputDevice(&buffer);
    conv->setPDFOptions(Poppler::PDFConverter::WithChanges);
    if (!conv->convert()) return {};
    return buffer.data();
}

void PdfDocument::readLayout()
{
    QMutexLocker l(&m_core->mutex);
    Poppler::Document *doc = m_core->doc.get();
    m_sizes.clear();
    m_outline.clear();
    if (!doc) return;
    const int n = doc->numPages();
    m_sizes.reserve(n);
    for (int i = 0; i < n; ++i) {
        std::unique_ptr<Poppler::Page> p = doc->page(i);
        m_sizes << (p ? p->pageSizeF() : QSizeF(612, 792));
    }
    // Revisions only grow, so pictures of the pages before (cached by QML) are never reused
    m_pageRev = QVector<int>(n, m_revision + 1);
    // Fields on any page (an empty AcroForm doesn't count)
    m_hasForms = false;
    if (doc->formType() != Poppler::Document::NoForm)
        for (int i = 0; i < n && !m_hasForms; ++i)
            if (std::unique_ptr<Poppler::Page> p = doc->page(i)) m_hasForms = !p->formFields().empty();
    m_encrypted = doc->isEncrypted();
    m_signed = !doc->signatures().empty();

    std::function<void(const QVector<Poppler::OutlineItem> &, int)> walk = [&](const QVector<Poppler::OutlineItem> &items, int level) {
        for (const Poppler::OutlineItem &item : items) {
            QVariantMap row{{"title", item.name()}, {"level", level}, {"page", -1}, {"top", 0.0}};
            if (QSharedPointer<const Poppler::LinkDestination> d = item.destination()) {
                row["page"] = d->pageNumber() - 1;
                row["top"] = d->isChangeTop() ? d->top() : 0.0;
            }
            m_outline << row;
            if (item.hasChildren() && level < 4) walk(item.children(), level + 1);
        }
    };
    walk(doc->outline(), 0);
}

// Annotations are found again by their name (NM), so give the ones without one a name.
void PdfDocument::ensureNames()
{
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc) return;
    for (int i = 0; i < m_core->doc->numPages(); ++i) {
        std::unique_ptr<Poppler::Page> p = m_core->doc->page(i);
        if (!p) continue;
        for (const std::unique_ptr<Poppler::Annotation> &a : p->annotations()) {
            if (a->subType() == Poppler::Annotation::ALink || a->subType() == Poppler::Annotation::AWidget) continue;
            if (a->uniqueName().isEmpty()) a->setUniqueName(newId());
        }
    }
}

// ---- pages --------------------------------------------------------------------------

QSizeF PdfDocument::pageSize(int page) const { return page >= 0 && page < m_sizes.size() ? m_sizes[page] : QSizeF(612, 792); }

QVariantList PdfDocument::pageSizes() const
{
    QVariantList list;
    for (const QSizeF &s : m_sizes) list << QVariantMap{{"w", s.width()}, {"h", s.height()}};
    return list;
}

int PdfDocument::pageRevision(int page) const { return page >= 0 && page < m_pageRev.size() ? m_pageRev[page] : 0; }

QString PdfDocument::pageLabel(int page) const
{
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc) return {};
    std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
    return p ? p->label() : QString();
}

void PdfDocument::touchPage(int page)
{
    if (page < 0 || page >= m_pageRev.size()) return;
    ++m_pageRev[page];
    ++m_revision;
    m_annots.remove(page);
    m_pendingAppearances.insert(page);
    emit pageChanged(page);
    emit revisionChanged();
}

void PdfDocument::touchAll()
{
    for (int i = 0; i < m_pageRev.size(); ++i) ++m_pageRev[i];
    m_annots.clear();
    ++m_revision;
    emit revisionChanged();
}

// ---- text --------------------------------------------------------------------------------

const QVector<PdfDocument::Word> &PdfDocument::words(int page)
{
    auto it = m_words.find(page);
    if (it != m_words.end()) return *it;
    QVector<Word> list;
    {
        QMutexLocker l(&m_core->mutex);
        if (m_core->doc && page >= 0 && page < m_core->doc->numPages()) {
            std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
            const QSizeF size = p->pageSizeF();
            int line = 0;
            QRectF prev;
            for (const std::unique_ptr<Poppler::TextBox> &box : p->textList()) {
                const QRectF b = box->boundingBox();
                const QRectF r(b.x() / size.width(), b.y() / size.height(), b.width() / size.width(), b.height() / size.height());
                if (!list.isEmpty()) {
                    const bool sameLine = qAbs(r.center().y() - prev.center().y()) < qMax(r.height(), prev.height()) * 0.55
                                          && r.left() >= prev.left() - 0.002;
                    if (!sameLine) ++line;
                }
                list.push_back(Word{box->text(), r, box->hasSpaceAfter(), line});
                prev = r;
            }
        }
    }
    return *m_words.insert(page, list);
}

int PdfDocument::wordCount(int page) { return int(words(page).size()); }

int PdfDocument::nearestWord(int page, qreal x, qreal y)
{
    const QVector<Word> &ws = words(page);
    if (ws.isEmpty()) return -1;
    int bestLine = -1;
    qreal bestDy = 1e9;
    for (const Word &w : ws) {
        const qreal dy = (y >= w.rect.top() && y <= w.rect.bottom()) ? 0 : qMin(qAbs(y - w.rect.top()), qAbs(y - w.rect.bottom()));
        if (dy < bestDy - 1e-9) { bestDy = dy; bestLine = w.line; }
    }
    int best = -1;
    qreal bestDx = 1e9;
    for (int i = 0; i < ws.size(); ++i) {
        if (ws[i].line != bestLine) continue;
        const QRectF &r = ws[i].rect;
        const qreal dx = (x >= r.left() && x <= r.right()) ? 0 : qMin(qAbs(x - r.left()), qAbs(x - r.right()));
        if (dx < bestDx) { bestDx = dx; best = i; }
    }
    return best;
}

int PdfDocument::wordAt(int page, qreal x, qreal y)
{
    const QVector<Word> &ws = words(page);
    for (int i = 0; i < ws.size(); ++i)
        if (ws[i].rect.adjusted(-0.002, -0.002, 0.002, 0.002).contains(QPointF(x, y))) return i;
    return -1;
}

QVariantList PdfDocument::selectionRects(int page, int from, int to)
{
    const QVector<Word> &ws = words(page);
    QVariantList out;
    if (ws.isEmpty()) return out;
    if (to < 0 || to >= ws.size()) to = int(ws.size()) - 1;
    from = qBound(0, from, int(ws.size()) - 1);
    if (from > to) std::swap(from, to);
    QRectF current;
    int line = -1;
    for (int i = from; i <= to; ++i) {
        if (ws[i].line != line && !current.isNull()) { out << rectMap(current); current = QRectF(); }
        line = ws[i].line;
        current = current.isNull() ? ws[i].rect : current.united(ws[i].rect);
    }
    if (!current.isNull()) out << rectMap(current);
    return out;
}

QString PdfDocument::selectionText(int startPage, int startWord, int endPage, int endWord)
{
    if (startPage > endPage || (startPage == endPage && startWord > endWord)) {
        std::swap(startPage, endPage);
        std::swap(startWord, endWord);
    }
    QString text;
    for (int p = startPage; p <= endPage && p < pageCount(); ++p) {
        const QVector<Word> &ws = words(p);
        const int from = p == startPage ? qMax(0, startWord) : 0;
        const int to = (p == endPage && endWord >= 0) ? qMin(endWord, int(ws.size()) - 1) : int(ws.size()) - 1;
        if (p != startPage && !text.isEmpty()) text += "\n\n";
        for (int i = from; i <= to; ++i) {
            text += ws[i].text;
            if (i < to) text += ws[i + 1].line != ws[i].line ? QStringLiteral("\n") : (ws[i].spaceAfter ? QStringLiteral(" ") : QString());
        }
    }
    return text;
}

QString PdfDocument::pageText(int page) { return selectionText(page, 0, page, -1); }

QVariantList PdfDocument::links(int page)
{
    QVariantList out;
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc || page < 0 || page >= m_core->doc->numPages()) return out;
    std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
    for (const std::unique_ptr<Poppler::Link> &link : p->links()) {
        QVariantMap m = rectMap(link->linkArea().normalized());
        if (link->linkType() == Poppler::Link::Goto) {
            auto *go = static_cast<Poppler::LinkGoto *>(link.get());
            if (go->isExternal()) continue;
            const Poppler::LinkDestination d = go->destination();
            m["kind"] = "page";
            m["page"] = d.pageNumber() - 1;
            m["top"] = d.isChangeTop() ? d.top() : 0.0;
        } else if (link->linkType() == Poppler::Link::Browse) {
            m["kind"] = "url";
            m["url"] = static_cast<Poppler::LinkBrowse *>(link.get())->url();
        } else continue;
        out << m;
    }
    return out;
}

int PdfDocument::find(const QString &text, bool matchCase, bool wholeWords)
{
    const int token = ++*m_findToken;
    if (text.isEmpty()) {
        if (m_searching) { m_searching = false; emit searchingChanged(); }
        return token;
    }
    m_searching = true;
    emit searchingChanged();
    std::shared_ptr<DocCore> core = m_core;
    std::shared_ptr<std::atomic<int>> current = m_findToken;
    QPointer<PdfDocument> self(this);
    Poppler::Page::SearchFlags flags = Poppler::Page::IgnoreDiacritics;
    if (!matchCase) flags |= Poppler::Page::IgnoreCase;
    if (wholeWords) flags |= Poppler::Page::WholeWords;
    const int pages = pageCount();
    auto post = [self, token](const QVariantList &batch, bool done) {
        QMetaObject::invokeMethod(qApp, [self, token, batch, done] {
            if (!self || token != self->m_findToken->load()) return;
            if (done) { self->m_searching = false; emit self->searchingChanged(); }
            emit self->found(token, batch, done);
        }, Qt::QueuedConnection);
    };
    QThreadPool::globalInstance()->start([core, current, token, text, flags, pages, post] {
        QVariantList batch;
        for (int i = 0; i < pages; ++i) {
            if (current->load() != token) return;
            QList<QRectF> rects;
            QSizeF size;
            {
                QMutexLocker l(&core->mutex);
                if (!core->doc || i >= core->doc->numPages()) break;
                std::unique_ptr<Poppler::Page> p = core->doc->page(i);
                if (!p) continue;
                rects = p->search(text, flags);
                size = p->pageSizeF();
            }
            for (const QRectF &r : rects)
                batch << QVariantMap{{"page", i}, {"x", r.x() / size.width()}, {"y", r.y() / size.height()},
                                     {"w", r.width() / size.width()}, {"h", r.height() / size.height()}};
            if (batch.size() >= 200 || (i % 20 == 19 && !batch.isEmpty())) { post(batch, false); batch.clear(); }
        }
        if (current->load() == token) post(batch, true);
    });
    return token;
}

void PdfDocument::stopFind()
{
    ++*m_findToken;
    if (m_searching) { m_searching = false; emit searchingChanged(); }
}

// ---- annotations ------------------------------------------------------------------------

std::unique_ptr<Poppler::Annotation> PdfDocument::findAnnot(Poppler::Page *page, const QString &id) const
{
    if (!page) return nullptr;
    for (std::unique_ptr<Poppler::Annotation> &a : page->annotations())
        if (a->uniqueName() == id) return std::move(a);
    return nullptr;
}

int PdfDocument::pageOfAnnotation(const QString &id)
{
    for (int i = 0; i < pageCount(); ++i)
        for (const QVariant &v : annotations(i))
            if (v.toMap().value("id").toString() == id) return i;
    return -1;
}

QVariantMap PdfDocument::specOf(Poppler::Annotation *a, int page)
{
    QVariantMap m = rectMap(a->boundary().normalized());
    m["id"] = a->uniqueName();
    m["page"] = page;
    const Poppler::Annotation::Style style = a->style();
    m["color"] = hex(style.color());
    m["opacity"] = style.opacity();
    m["width"] = style.width();
    m["contents"] = a->contents();
    m["author"] = a->author();
    QDateTime when = a->modificationDate().isValid() ? a->modificationDate() : a->creationDate();
    m["date"] = when.isValid() ? QLocale().toString(when.toLocalTime(), QLocale::ShortFormat) : QString();
    QString type = "other";
    switch (a->subType()) {
    case Poppler::Annotation::AInk: {
        type = "ink";
        QVariantList paths;
        for (const QVector<QPointF> &path : static_cast<Poppler::InkAnnotation *>(a)->inkPaths()) paths << QVariant(flatFrom(path));
        m["paths"] = paths;
        break;
    }
    case Poppler::Annotation::AGeom:
        type = a->uniqueName().startsWith(kRedactPrefix) ? "redact"
             : (static_cast<Poppler::GeomAnnotation *>(a)->geomType() == Poppler::GeomAnnotation::InscribedCircle ? "oval" : "rect");
        break;
    case Poppler::Annotation::ALine: {
        auto *line = static_cast<Poppler::LineAnnotation *>(a);
        const bool arrow = line->lineEndStyle() != Poppler::LineAnnotation::None || line->lineStartStyle() != Poppler::LineAnnotation::None;
        type = line->lineType() == Poppler::LineAnnotation::StraightLine ? (arrow ? "arrow" : "line") : "other";
        m["points"] = flatFrom(line->linePoints());
        break;
    }
    case Poppler::Annotation::AHighlight: {
        auto *h = static_cast<Poppler::HighlightAnnotation *>(a);
        switch (h->highlightType()) {
        case Poppler::HighlightAnnotation::Highlight: type = "highlight"; break;
        case Poppler::HighlightAnnotation::Underline: type = "underline"; break;
        case Poppler::HighlightAnnotation::StrikeOut: type = "strike"; break;
        case Poppler::HighlightAnnotation::Squiggly: type = "squiggly"; break;
        }
        QVariantList quads;
        for (const Poppler::HighlightAnnotation::Quad &q : h->highlightQuads()) {
            quads << QVariant(rectMap(boundsOf({q.points[0], q.points[1], q.points[2], q.points[3]})));
        }
        m["quads"] = quads;
        break;
    }
    case Poppler::Annotation::AText: {
        auto *t = static_cast<Poppler::TextAnnotation *>(a);
        type = t->textType() == Poppler::TextAnnotation::Linked ? "note" : "text";
        if (type == "text") {
            m["color"] = hex(t->textColor()).isEmpty() ? QStringLiteral("#000000") : hex(t->textColor());
            m["fontSize"] = t->textFont().pointSizeF() > 0 ? t->textFont().pointSizeF() : 12.0;
        }
        break;
    }
    case Poppler::Annotation::AStamp: type = "stamp"; break;
    default: break;
    }
    m["type"] = type;
    m["label"] = type == "stamp" && a->uniqueName().startsWith(QStringLiteral("pdfmason-sig-")) ? tr("Signature") : label(type);
    static const QStringList movable{"ink", "rect", "oval", "line", "arrow", "note", "text", "stamp", "redact"};
    m["editable"] = movable.contains(type);
    return m;
}

QVariantList PdfDocument::annotations(int page)
{
    auto it = m_annots.find(page);
    if (it != m_annots.end()) return *it;
    QVariantList list;
    {
        QMutexLocker l(&m_core->mutex);
        if (m_core->doc && page >= 0 && page < m_core->doc->numPages()) {
            std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
            for (const std::unique_ptr<Poppler::Annotation> &a : p->annotations()) {
                if (a->subType() == Poppler::Annotation::ALink || a->subType() == Poppler::Annotation::AWidget) continue;
                if (a->flags() & Poppler::Annotation::Hidden) continue;
                list << specOf(a.get(), page);
            }
        }
    }
    m_annots.insert(page, list);
    return list;
}

QVariantList PdfDocument::comments()
{
    QVariantList out;
    for (int i = 0; i < pageCount(); ++i) {
        const QVariantList list = annotations(i);
        for (const QVariant &v : list) {
            QVariantMap m = v.toMap();
            const QString type = m.value("type").toString();
            if (type == "highlight" || type == "underline" || type == "strike" || type == "squiggly") {
                QRectF all;
                for (const QVariant &q : m.value("quads").toList()) all = all.isNull() ? rectFrom(q.toMap()) : all.united(rectFrom(q.toMap()));
                QMutexLocker l(&m_core->mutex);
                if (m_core->doc && !all.isNull()) {
                    std::unique_ptr<Poppler::Page> p = m_core->doc->page(i);
                    const QSizeF s = p->pageSizeF();
                    const QRectF pts(all.x() * s.width(), all.y() * s.height(), all.width() * s.width(), all.height() * s.height());
                    m["quote"] = p->text(pts.adjusted(-1, -1, 1, 1)).simplified();
                }
            }
            out << m;
        }
    }
    return out;
}

bool PdfDocument::recreatable(const QVariantMap &spec) const
{
    static const QStringList kinds{"ink", "rect", "oval", "line", "arrow", "highlight", "underline", "strike", "squiggly", "note", "text", "redact"};
    const QString type = spec.value("type").toString();
    return kinds.contains(type) || (type == "stamp" && m_stampImages.contains(spec.value("id").toString()));
}

std::unique_ptr<Poppler::Annotation> PdfDocument::create(int page, const QVariantMap &spec, const QImage &stamp)
{
    const QString type = spec.value("type").toString();
    std::unique_ptr<Poppler::Annotation> a;
    if (type == "ink") a = std::make_unique<Poppler::InkAnnotation>();
    else if (type == "rect" || type == "oval" || type == "redact") {
        auto g = std::make_unique<Poppler::GeomAnnotation>();
        g->setGeomType(type == "oval" ? Poppler::GeomAnnotation::InscribedCircle : Poppler::GeomAnnotation::InscribedSquare);
        a = std::move(g);
    } else if (type == "line" || type == "arrow") {
        auto l = std::make_unique<Poppler::LineAnnotation>(Poppler::LineAnnotation::StraightLine);
        if (type == "arrow") l->setLineEndStyle(Poppler::LineAnnotation::OpenArrow);
        a = std::move(l);
    } else if (type == "highlight" || type == "underline" || type == "strike" || type == "squiggly") {
        auto h = std::make_unique<Poppler::HighlightAnnotation>();
        h->setHighlightType(type == "underline" ? Poppler::HighlightAnnotation::Underline
                          : type == "strike"  ? Poppler::HighlightAnnotation::StrikeOut
                          : type == "squiggly" ? Poppler::HighlightAnnotation::Squiggly
                                              : Poppler::HighlightAnnotation::Highlight);
        a = std::move(h);
    } else if (type == "note") {
        auto t = std::make_unique<Poppler::TextAnnotation>(Poppler::TextAnnotation::Linked);
        t->setTextIcon(QStringLiteral("Comment"));
        a = std::move(t);
    } else if (type == "text") {
        a = std::make_unique<Poppler::TextAnnotation>(Poppler::TextAnnotation::InPlace);
    } else if (type == "stamp") {
        auto s = std::make_unique<Poppler::StampAnnotation>();
        if (!stamp.isNull()) s->setStampCustomImage(stamp);
        a = std::move(s);
    }
    if (!a) return nullptr;
    a->setUniqueName(spec.value("id").toString());
    a->setAuthor(spec.contains("author") && !spec.value("author").toString().isEmpty() ? spec.value("author").toString() : s_author);
    a->setCreationDate(QDateTime::currentDateTime());
    a->setModificationDate(QDateTime::currentDateTime());
    applySpec(a.get(), page, spec);
    return a;
}

void PdfDocument::applySpec(Poppler::Annotation *a, int page, const QVariantMap &spec)
{
    Q_UNUSED(page);
    const QString type = spec.value("type").toString();
    a->setBoundary(rectFrom(spec));
    if (type == "ink") {
        QList<QVector<QPointF>> paths;
        for (const QVariant &p : spec.value("paths").toList()) paths << pointsFrom(p.toList());
        static_cast<Poppler::InkAnnotation *>(a)->setInkPaths(paths);
    } else if (type == "line" || type == "arrow") {
        static_cast<Poppler::LineAnnotation *>(a)->setLinePoints(pointsFrom(spec.value("points").toList()));
    } else if (type == "highlight" || type == "underline" || type == "strike" || type == "squiggly") {
        QList<Poppler::HighlightAnnotation::Quad> quads;
        for (const QVariant &v : spec.value("quads").toList()) {
            const QRectF r = rectFrom(v.toMap());
            Poppler::HighlightAnnotation::Quad q;
            // Clockwise, as poppler-qt wants them (it swaps them into PDF order itself)
            q.points[0] = r.topLeft();
            q.points[1] = r.topRight();
            q.points[2] = r.bottomRight();
            q.points[3] = r.bottomLeft();
            q.capStart = q.capEnd = false;
            q.feather = 0;
            quads << q;
        }
        static_cast<Poppler::HighlightAnnotation *>(a)->setHighlightQuads(quads);
    }

    Poppler::Annotation::Style style = a->style();
    const QColor color(spec.value("color").toString());
    if (type == "text") {
        auto *t = static_cast<Poppler::TextAnnotation *>(a);
        QFont font(QStringLiteral("Helvetica"));
        font.setPointSizeF(spec.value("fontSize", 12).toReal() > 0 ? spec.value("fontSize", 12).toReal() : 12);
        t->setTextFont(font);
        t->setTextColor(color.isValid() ? color : QColor(Qt::black));
        style.setColor(QColor(Qt::transparent));
        style.setWidth(0);
    } else if (type == "redact") {
        style.setColor(QColor("#DC2626"));
        style.setWidth(1.5);
    } else {
        if (color.isValid()) style.setColor(color);
        if (spec.contains("width")) style.setWidth(qBound(0.25, spec.value("width").toReal(), 24.0));
    }
    if (spec.contains("opacity")) style.setOpacity(qBound(0.05, spec.value("opacity").toReal(), 1.0));
    a->setStyle(style);
    if (spec.contains("contents")) a->setContents(spec.value("contents").toString());
    else if (type == "redact") a->setContents(tr("Marked for redaction"));
    a->setModificationDate(QDateTime::currentDateTime());
}

QString PdfDocument::addFromSpec(int page, QVariantMap spec, const QImage &stamp, const QString &opLabel)
{
    if (page < 0 || page >= pageCount()) return {};
    const QString type = spec.value("type").toString();
    if (spec.value("id").toString().isEmpty())
        spec["id"] = newId(type == "redact" ? kRedactPrefix : (type == "stamp" ? QStringLiteral("pdfmason-sig-") : QStringLiteral("pdfmason-")));
    // Bounding boxes for strokes, from their points, with room for the pen.
    const QSizeF size = pageSize(page);
    if (type == "ink" || type == "line" || type == "arrow") {
        QVector<QPointF> all;
        const QVariantList groups = type == "ink" ? spec.value("paths").toList() : QVariantList{spec.value("points")};
        for (const QVariant &g : groups) all += pointsFrom(g.toList());
        QRectF box = boundsOf(all);
        const qreal pad = (spec.value("width", 2).toReal() / 2 + (type == "arrow" ? 10 : 2));
        box.adjust(-pad / size.width(), -pad / size.height(), pad / size.width(), pad / size.height());
        spec["x"] = box.x(); spec["y"] = box.y(); spec["w"] = box.width(); spec["h"] = box.height();
    } else if (type == "note") {
        spec["w"] = 22 / size.width();
        spec["h"] = 22 / size.height();
    }
    const QString id = spec.value("id").toString();
    {
        QMutexLocker l(&m_core->mutex);
        if (!m_core->doc) return {};
        std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
        std::unique_ptr<Poppler::Annotation> a = create(page, spec, stamp);
        if (!p || !a) return {};
        p->addAnnotation(a.get());
    }
    if (!stamp.isNull()) m_stampImages.insert(id, stamp);
    touchPage(page);
    if (!opLabel.isEmpty()) {
        Op op;
        op.kind = Op::Add;
        op.label = opLabel;
        op.page = page;
        op.id = id;
        op.after = annotation(id);
        if (op.after.isEmpty()) op.after = spec;
        op.image = stamp;
        push(op);
    }
    return id;
}

QString PdfDocument::addAnnotation(int page, const QVariantMap &spec)
{
    return addFromSpec(page, spec, QImage(), tr("Add %1").arg(label(spec.value("type").toString())));
}

QString PdfDocument::markText(int startPage, int startWord, int endPage, int endWord, const QString &type, const QString &color)
{
    if (startPage > endPage || (startPage == endPage && startWord > endWord)) {
        std::swap(startPage, endPage);
        std::swap(startWord, endWord);
    }
    QString first;
    for (int p = startPage; p <= endPage; ++p) {
        const QVariantList rects = selectionRects(p, p == startPage ? startWord : 0, p == endPage ? endWord : -1);
        if (rects.isEmpty()) continue;
        QRectF box;
        for (const QVariant &r : rects) box = box.isNull() ? rectFrom(r.toMap()) : box.united(rectFrom(r.toMap()));
        QVariantMap spec = rectMap(box);
        spec["type"] = type;
        spec["quads"] = rects;
        spec["color"] = color;
        const QString id = addFromSpec(p, spec, QImage(), tr("Add %1").arg(label(type)));
        if (first.isEmpty()) first = id;
    }
    return first;
}

QString PdfDocument::addStamp(int page, const QString &imagePath, qreal x, qreal y, qreal w)
{
    QImageReader reader(imagePath);
    const QImage image = reader.read();
    if (image.isNull() || page < 0 || page >= pageCount()) return {};
    const QSizeF size = pageSize(page);
    const qreal h = w * size.width() * image.height() / qMax(1, image.width()) / size.height();
    QVariantMap spec{{"type", "stamp"}, {"x", qBound(0.0, x - w / 2, 1 - w)}, {"y", qBound(0.0, y - h / 2, qMax(0.0, 1 - h))}, {"w", w}, {"h", h}};
    return addFromSpec(page, spec, image, tr("Add Signature"));
}

QVariantMap PdfDocument::annotation(const QString &id)
{
    for (int i = 0; i < pageCount(); ++i)
        for (const QVariant &v : annotations(i))
            if (v.toMap().value("id").toString() == id) return v.toMap();
    return {};
}

void PdfDocument::setAnnotationRect(const QString &id, qreal x, qreal y, qreal w, qreal h)
{
    const QVariantMap before = annotation(id);
    if (before.isEmpty() || !before.value("editable").toBool()) return;
    const QRectF from = rectFrom(before), to(x, y, qMax(0.002, w), qMax(0.002, h));
    QVariantMap after = before;
    after["x"] = to.x(); after["y"] = to.y(); after["w"] = to.width(); after["h"] = to.height();
    const QString type = before.value("type").toString();
    if (type == "ink") {
        QVariantList paths;
        for (const QVariant &p : before.value("paths").toList()) {
            QVector<QPointF> pts = pointsFrom(p.toList());
            for (QPointF &pt : pts) pt = mapPoint(pt, from, to);
            paths << QVariant(flatFrom(pts));
        }
        after["paths"] = paths;
    } else if (type == "line" || type == "arrow") {
        QVector<QPointF> pts = pointsFrom(before.value("points").toList());
        for (QPointF &pt : pts) pt = mapPoint(pt, from, to);
        after["points"] = flatFrom(pts);
    } else if (type == "note") {
        after["w"] = before.value("w");
        after["h"] = before.value("h");
    }
    Op op;
    op.kind = Op::Change;
    op.label = from.size() == to.size() ? tr("Move %1").arg(before.value("label").toString()) : tr("Resize %1").arg(before.value("label").toString());
    op.page = before.value("page").toInt();
    op.id = id;
    op.before = before;
    op.after = after;
    apply(op, true);
    push(op);
}

void PdfDocument::setAnnotationColor(const QString &id, const QString &color)
{
    const QVariantMap before = annotation(id);
    if (before.isEmpty() || before.value("type") == "redact" || before.value("color") == color) return;
    QVariantMap after = before;
    after["color"] = color;
    Op op;
    op.kind = Op::Change;
    op.label = tr("Change Colour");
    op.page = before.value("page").toInt();
    op.id = id;
    op.before = before;
    op.after = after;
    apply(op, true);
    push(op);
}

void PdfDocument::setAnnotationWidth(const QString &id, qreal width)
{
    const QVariantMap before = annotation(id);
    if (before.isEmpty() || qFuzzyCompare(before.value("width").toReal(), width)) return;
    QVariantMap after = before;
    after["width"] = width;
    Op op;
    op.kind = Op::Change;
    op.label = tr("Change Line Width");
    op.page = before.value("page").toInt();
    op.id = id;
    op.before = before;
    op.after = after;
    apply(op, true);
    push(op);
}

void PdfDocument::setAnnotationContents(const QString &id, const QString &text)
{
    const QVariantMap before = annotation(id);
    if (before.isEmpty() || before.value("contents").toString() == text) return;
    QVariantMap after = before;
    after["contents"] = text;
    Op op;
    op.kind = Op::Change;
    op.label = tr("Edit Comment");
    op.page = before.value("page").toInt();
    op.id = id;
    op.before = before;
    op.after = after;
    apply(op, true);
    push(op);
}

void PdfDocument::removeAnnotation(const QString &id)
{
    const QVariantMap before = annotation(id);
    if (before.isEmpty()) return;
    const int page = before.value("page").toInt();
    Op op;
    op.label = tr("Delete %1").arg(before.value("label").toString());
    op.page = page;
    op.id = id;
    op.before = before;
    op.image = m_stampImages.value(id);
    if (recreatable(before)) {
        op.kind = Op::Remove;
        apply(op, true);
    } else {
        // Kinds PDFMason can't draw again exactly: keep the whole file instead.
        op.kind = Op::Snapshot;
        op.bytesBefore = currentBytes();
        {
            QMutexLocker l(&m_core->mutex);
            std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
            if (std::unique_ptr<Poppler::Annotation> a = findAnnot(p.get(), id)) p->removeAnnotation(a.release());   // Poppler deletes it
        }
        touchPage(page);
        op.bytesAfter = currentBytes();
    }
    push(op);
}

// ---- forms ----------------------------------------------------------------------------------

QVariantList PdfDocument::formFields(int page)
{
    QVariantList out;
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc || page < 0 || page >= m_core->doc->numPages()) return out;
    std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
    for (const std::unique_ptr<Poppler::FormField> &f : p->formFields()) {
        if (!f->isVisible()) continue;
        QVariantMap m = rectMap(f->rect().normalized());
        m["id"] = f->id();
        m["name"] = f->uiName().isEmpty() ? f->name() : f->uiName();
        m["readOnly"] = f->isReadOnly();
        switch (f->type()) {
        case Poppler::FormField::FormButton: {
            auto *b = static_cast<Poppler::FormFieldButton *>(f.get());
            if (b->buttonType() == Poppler::FormFieldButton::Push) continue;
            m["kind"] = b->buttonType() == Poppler::FormFieldButton::Radio ? "radio" : "check";
            m["checked"] = b->state();
            break;
        }
        case Poppler::FormField::FormText: {
            auto *t = static_cast<Poppler::FormFieldText *>(f.get());
            if (t->textType() == Poppler::FormFieldText::FileSelect) continue;
            m["kind"] = "text";
            m["value"] = t->text();
            m["multiline"] = t->textType() == Poppler::FormFieldText::Multiline;
            m["password"] = t->isPassword();
            m["maxLength"] = t->maximumLength();
            m["fontSize"] = t->getFontSize();
            break;
        }
        case Poppler::FormField::FormChoice: {
            auto *c = static_cast<Poppler::FormFieldChoice *>(f.get());
            m["kind"] = "choice";
            m["choices"] = c->choices();
            const QList<int> cur = c->currentChoices();
            m["current"] = cur.isEmpty() ? -1 : cur.first();
            m["value"] = c->isEditable() && !c->editChoice().isEmpty() ? c->editChoice()
                       : (cur.isEmpty() ? QString() : c->choices().value(cur.first()));
            break;
        }
        case Poppler::FormField::FormSignature:
            m["kind"] = "signature";
            break;
        }
        out << m;
    }
    return out;
}

QVariantMap PdfDocument::setFieldValue(int page, int fieldId, const QVariant &value, bool record)
{
    QVariant before;
    {
        QMutexLocker l(&m_core->mutex);
        if (!m_core->doc || page < 0 || page >= m_core->doc->numPages()) return fail(QString());
        std::unique_ptr<Poppler::Page> p = m_core->doc->page(page);
        for (const std::unique_ptr<Poppler::FormField> &f : p->formFields()) {
            if (f->id() != fieldId || f->isReadOnly()) continue;
            if (f->type() == Poppler::FormField::FormText) {
                auto *t = static_cast<Poppler::FormFieldText *>(f.get());
                before = t->text();
                if (before.toString() == value.toString()) return ok();
                t->setText(value.toString());
            } else if (f->type() == Poppler::FormField::FormButton) {
                auto *b = static_cast<Poppler::FormFieldButton *>(f.get());
                before = b->state();
                if (before.toBool() == value.toBool()) return ok();
                b->setState(value.toBool());
            } else if (f->type() == Poppler::FormField::FormChoice) {
                auto *c = static_cast<Poppler::FormFieldChoice *>(f.get());
                before = c->currentChoices().value(0, -1);
                if (before.toInt() == value.toInt()) return ok();
                c->setCurrentChoices(value.toInt() >= 0 ? QList<int>{value.toInt()} : QList<int>{});
            }
            break;
        }
    }
    if (!before.isValid()) return fail(QString());
    touchPage(page);
    if (record) {
        Op op;
        op.kind = Op::Field;
        op.label = tr("Fill In Field");
        op.page = page;
        op.fieldId = fieldId;
        op.before = {{"value", before}};
        op.after = {{"value", value}};
        push(op);
    }
    return ok();
}

void PdfDocument::setFieldText(int page, int fieldId, const QString &text) { setFieldValue(page, fieldId, text, true); }
void PdfDocument::setFieldChecked(int page, int fieldId, bool checked) { setFieldValue(page, fieldId, checked, true); }
void PdfDocument::setFieldChoice(int page, int fieldId, int choice) { setFieldValue(page, fieldId, choice, true); }

// ---- undo ------------------------------------------------------------------------------------

void PdfDocument::push(Op op)
{
    if (m_cleanDepth > m_undo.size()) m_cleanDepth = -1;   // the saved state was undone and replaced
    m_undo << op;
    m_redo.clear();
    while (m_undo.size() > kUndoLimit) {
        m_undo.removeFirst();
        m_cleanDepth = m_cleanDepth > 0 ? m_cleanDepth - 1 : -1;
    }
    emit undoChanged();
    emit modifiedChanged();
}

void PdfDocument::apply(const Op &op, bool forward)
{
    auto removeId = [&](const QString &id, int page) {
        {
            QMutexLocker l(&m_core->mutex);
            std::unique_ptr<Poppler::Page> p = m_core->doc ? m_core->doc->page(page) : nullptr;
            if (std::unique_ptr<Poppler::Annotation> a = findAnnot(p.get(), id)) p->removeAnnotation(a.release());   // Poppler deletes it
        }
        touchPage(page);
    };
    switch (op.kind) {
    case Op::Add:
        if (forward) addFromSpec(op.page, op.after, op.image, QString());
        else removeId(op.id, op.page);
        break;
    case Op::Remove:
        if (forward) removeId(op.id, op.page);
        else addFromSpec(op.page, op.before, op.image, QString());
        break;
    case Op::Change: {
        {
            QMutexLocker l(&m_core->mutex);
            std::unique_ptr<Poppler::Page> p = m_core->doc ? m_core->doc->page(op.page) : nullptr;
            if (std::unique_ptr<Poppler::Annotation> a = findAnnot(p.get(), op.id)) applySpec(a.get(), op.page, forward ? op.after : op.before);
        }
        touchPage(op.page);
        break;
    }
    case Op::Field:
        setFieldValue(op.page, op.fieldId, (forward ? op.after : op.before).value("value"), false);
        break;
    case Op::Snapshot:
        reloadBytes(forward ? op.bytesAfter : op.bytesBefore);
        break;
    }
}

void PdfDocument::undo()
{
    if (m_undo.isEmpty()) return;
    Op op = m_undo.takeLast();
    apply(op, false);
    m_redo << op;
    emit undoChanged();
    emit modifiedChanged();
}

void PdfDocument::redo()
{
    if (m_redo.isEmpty()) return;
    Op op = m_redo.takeLast();
    apply(op, true);
    m_undo << op;
    emit undoChanged();
    emit modifiedChanged();
}

// ---- reshaping pages ------------------------------------------------------------------------

QVariantMap PdfDocument::reshape(const QString &opLabel, const std::function<QByteArray(const QByteArray &, QString *)> &change)
{
    generatePendingAppearances();
    const QByteArray before = currentBytes();
    if (before.isEmpty()) return fail(tr("The document couldn't be read."));
    QString error;
    const QByteArray after = change(before, &error);
    if (after.isEmpty()) return fail(error.isEmpty() ? tr("That didn't work.") : error);
    if (!reloadBytes(after)) return fail(tr("The changed document couldn't be read."));
    Op op;
    op.kind = Op::Snapshot;
    op.label = opLabel;
    op.bytesBefore = before;
    op.bytesAfter = after;
    push(op);
    return ok();
}

QVariantMap PdfDocument::rotatePages(const QVariantList &pages, int degrees)
{
    const QList<int> list = intList(pages);
    if (list.isEmpty()) return fail(tr("Choose pages first."));
    return reshape(list.size() == 1 ? tr("Rotate Page") : tr("Rotate Pages"), [&](const QByteArray &pdf, QString *error) {
        const pdfops::Result r = pdfops::rotate(pdf, m_password, list, degrees);
        *error = r.error;
        return r.bytes;
    });
}

QVariantMap PdfDocument::deletePages(const QVariantList &pages)
{
    const QList<int> list = intList(pages);
    if (list.isEmpty()) return fail(tr("Choose pages first."));
    if (list.size() >= pageCount()) return fail(tr("A PDF needs at least one page."));
    QList<int> order;
    for (int i = 0; i < pageCount(); ++i)
        if (!list.contains(i)) order << i;
    return reshape(list.size() == 1 ? tr("Delete Page") : tr("Delete Pages"), [&](const QByteArray &pdf, QString *error) {
        const pdfops::Result r = pdfops::reorder(pdf, m_password, order);
        *error = r.error;
        return r.bytes;
    });
}

QVariantMap PdfDocument::duplicatePages(const QVariantList &pages)
{
    const QList<int> list = intList(pages);
    if (list.isEmpty()) return fail(tr("Choose pages first."));
    QList<int> order;
    for (int i = 0; i < pageCount(); ++i) {
        order << i;
        if (list.contains(i)) order << i;
    }
    return reshape(list.size() == 1 ? tr("Duplicate Page") : tr("Duplicate Pages"), [&](const QByteArray &pdf, QString *error) {
        const pdfops::Result r = pdfops::reorder(pdf, m_password, order);
        *error = r.error;
        return r.bytes;
    });
}

QVariantMap PdfDocument::movePages(const QVariantList &pages, int before)
{
    const QList<int> list = intList(pages);
    if (list.isEmpty()) return fail(QString());
    QList<int> rest, order;
    for (int i = 0; i < pageCount(); ++i)
        if (!list.contains(i)) rest << i;
    // Where `before` lands once the moved pages are out of the way
    int at = 0;
    for (int i = 0; i < before && i < pageCount(); ++i)
        if (!list.contains(i)) ++at;
    order = rest.mid(0, at) + list + rest.mid(at);
    bool same = true;
    for (int i = 0; i < order.size(); ++i) same = same && order[i] == i;
    if (same) return ok();
    return reshape(list.size() == 1 ? tr("Move Page") : tr("Move Pages"), [&](const QByteArray &pdf, QString *error) {
        const pdfops::Result r = pdfops::reorder(pdf, m_password, order);
        *error = r.error;
        return r.bytes;
    });
}

QVariantMap PdfDocument::insertFiles(const QStringList &paths, int at)
{
    if (paths.isEmpty()) return fail(QString());
    QList<QByteArray> parts;
    QStringList pictures;
    for (const QString &path : paths) {
        if (isImageFile(path)) { pictures << path; continue; }
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) return fail(tr("“%1” couldn't be read.").arg(QFileInfo(path).fileName()));
        parts << f.readAll();
    }
    if (!pictures.isEmpty()) parts << pdfops::fromImages(pictures, nullptr);
    parts.removeAll(QByteArray());
    if (parts.isEmpty()) return fail(tr("There was nothing to insert."));
    QByteArray other = parts.first();
    if (parts.size() > 1) {
        const pdfops::Result c = pdfops::combine(parts);
        if (!c.ok()) return fail(c.error);
        other = c.bytes;
    }
    return reshape(tr("Insert Pages"), [&](const QByteArray &pdf, QString *error) {
        const pdfops::Result r = pdfops::insert(pdf, m_password, other, at);
        *error = r.error;
        return r.bytes;
    });
}

QVariantMap PdfDocument::extractPages(const QVariantList &pages, const QString &path)
{
    const QList<int> list = intList(pages);
    if (list.isEmpty()) return fail(tr("Choose pages first."));
    generatePendingAppearances();
    pdfops::Result r = pdfops::extract(currentBytes(), m_password, list);
    if (r.ok()) r = pdfops::addAppearances(r.bytes, QByteArray());
    if (!r.ok()) return fail(r.error);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(r.bytes) != r.bytes.size() || !f.commit())
        return fail(tr("“%1” couldn't be saved: %2").arg(QFileInfo(path).fileName(), f.errorString()));
    return ok();
}

// ---- saving ------------------------------------------------------------------------------------

// Free-text boxes get their drawn appearance when Poppler draws them; draw
// changed pages (tiny) so that appearance is in the file.
void PdfDocument::generatePendingAppearances()
{
    if (m_pendingAppearances.isEmpty()) return;
    QMutexLocker l(&m_core->mutex);
    if (!m_core->doc) return;
    for (int page : std::as_const(m_pendingAppearances))
        if (std::unique_ptr<Poppler::Page> p = m_core->doc->page(page)) p->renderToImage(4, 4);
    m_pendingAppearances.clear();
}

QVariantMap PdfDocument::save(const QString &path)
{
    const QString target = path.isEmpty() ? m_path : QFileInfo(path).absoluteFilePath();
    if (target.isEmpty()) return fail(tr("Choose where to save it."));
    generatePendingAppearances();
    QByteArray bytes = currentBytes();
    if (bytes.isEmpty()) return fail(tr("The document couldn't be written."));
    // Drawn appearances, so other apps show the markup (not for digitally
    // signed files: rewriting them would break the signature).
    if (!m_signed) {
        const pdfops::Result r = pdfops::addAppearances(bytes, m_password);
        if (r.ok()) bytes = r.bytes;
    }
    QSaveFile f(target);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
        return fail(tr("“%1” couldn't be saved: %2").arg(QFileInfo(target).fileName(), f.errorString()));
    m_path = target;
    m_untitled = false;
    m_dirtyNew = false;
    m_cleanDepth = int(m_undo.size());
    emit pathChanged();
    emit modifiedChanged();
    return ok();
}

int PdfDocument::redactionCount()
{
    int n = 0;
    for (int i = 0; i < pageCount(); ++i)
        for (const QVariant &v : annotations(i))
            if (v.toMap().value("type") == "redact") ++n;
    return n;
}

QByteArray PdfDocument::redactedBytes(QString *error)
{
    QMap<int, QImage> images;
    QMap<int, QSizeF> sizes;
    {
        QMutexLocker l(&m_core->mutex);
        if (!m_core->doc) return {};
        for (int i = 0; i < m_core->doc->numPages(); ++i) {
            std::unique_ptr<Poppler::Page> p = m_core->doc->page(i);
            std::vector<std::unique_ptr<Poppler::Annotation>> all = p->annotations();
            QList<Poppler::Annotation *> marks;
            for (const std::unique_ptr<Poppler::Annotation> &a : all)
                if (a->uniqueName().startsWith(kRedactPrefix)) marks << a.get();
            if (marks.isEmpty()) continue;
            QList<QRectF> boxes;
            for (Poppler::Annotation *m : marks) {
                boxes << m->boundary().normalized();
                m->setFlags(m->flags() | Poppler::Annotation::Hidden);
            }
            // Everything else on the page (text, pictures, comments, fields) is drawn in.
            QImage image = p->renderToImage(300, 300);
            for (Poppler::Annotation *m : marks) m->setFlags(m->flags() & ~Poppler::Annotation::Flags(Poppler::Annotation::Hidden));
            if (image.isNull()) {
                if (error) *error = tr("Page %1 couldn't be drawn.").arg(i + 1);
                return {};
            }
            image = image.convertToFormat(QImage::Format_RGB888);
            QPainter painter(&image);
            for (const QRectF &b : boxes)
                painter.fillRect(QRectF(b.x() * image.width() - 1, b.y() * image.height() - 1, b.width() * image.width() + 2,
                                        b.height() * image.height() + 2), Qt::black);
            painter.end();
            images.insert(i, image);
            sizes.insert(i, p->pageSizeF());
        }
    }
    if (images.isEmpty()) {
        if (error) *error = tr("Nothing is marked for redaction.");
        return {};
    }
    const pdfops::Result r = pdfops::replaceWithImages(currentBytes(), m_password, images, sizes);
    if (!r.ok() && error) *error = r.error;
    return r.bytes;
}

QVariantMap PdfDocument::applyRedactions()
{
    if (redactionCount() == 0) return fail(tr("Nothing is marked for redaction."));
    generatePendingAppearances();
    const QByteArray before = currentBytes();
    QString error;
    const QByteArray after = redactedBytes(&error);
    if (after.isEmpty()) return fail(error);
    if (!reloadBytes(after)) return fail(tr("The redacted document couldn't be read."));
    Op op;
    op.kind = Op::Snapshot;
    op.label = tr("Apply Redactions");
    op.bytesBefore = before;
    op.bytesAfter = after;
    push(op);
    return ok();
}

QVariantMap PdfDocument::saveShareable(const QString &path, const QVariantMap &options)
{
    generatePendingAppearances();
    const bool redact = options.value("redact", true).toBool() && redactionCount() > 0;
    QString error;
    const QByteArray bytes = redact ? redactedBytes(&error) : currentBytes();
    if (bytes.isEmpty()) return fail(error.isEmpty() ? tr("The document couldn't be read.") : error);

    pdfops::FinalizeOptions o;
    o.flatten = options.value("flatten", true).toBool();
    o.removeHiddenData = options.value("strip", true).toBool();
    o.newPassword = options.value("password").toString();
    if (options.value("summary").toBool()) {
        QVariantList rows;
        for (const QVariant &v : comments()) {
            const QVariantMap c = v.toMap();
            if (c.value("type") == "redact") continue;
            QString text = c.value("contents").toString();
            if (c.contains("quote") && !c.value("quote").toString().isEmpty())
                text = "“" + c.value("quote").toString() + "”" + (text.isEmpty() ? QString() : "\n" + text);
            rows << QVariantMap{{"page", c.value("page")}, {"kind", c.value("label")}, {"author", c.value("author")},
                                {"date", c.value("date")}, {"text", text}};
        }
        o.appendPdf = pdfops::commentSummary(name(), rows);
    }
    // Marks that weren't applied are only boxes: they don't go into the copy.
    pdfops::Result r = pdfops::finalize(bytes, m_password, o);
    if (!r.ok()) return fail(r.error);
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(r.bytes) != r.bytes.size() || !f.commit())
        return fail(tr("“%1” couldn't be saved: %2").arg(QFileInfo(path).fileName(), f.errorString()));
    return ok();
}

// ---- tests ----------------------------------------------------------------------------------------

QString PdfDocument::describeFile(const QString &path)
{
    QString out;
    QTextStream s(&out);
    std::unique_ptr<Poppler::Document> doc = Poppler::Document::load(path);
    if (!doc) return QStringLiteral("not a PDF\n");
    if (doc->isLocked()) return QStringLiteral("encrypted: yes (locked, needs a password)\n");
    s << "pages: " << doc->numPages() << "\n";
    s << "encrypted: " << (doc->isEncrypted() ? "yes" : "no") << "\n";
    s << "title: " << doc->title() << " | author: " << doc->author() << " | producer: " << doc->producer() << "\n";
    s << "forms: " << (doc->formType() != Poppler::Document::NoForm ? "yes" : "no") << "\n";
    for (int i = 0; i < doc->numPages(); ++i) {
        std::unique_ptr<Poppler::Page> p = doc->page(i);
        const QSizeF size = p->pageSizeF();
        s << "page " << i + 1 << ": " << size.width() << "x" << size.height();
        QStringList kinds;
        for (const std::unique_ptr<Poppler::Annotation> &a : p->annotations()) kinds << QString::number(int(a->subType())) + (a->contents().isEmpty() ? QString() : "(" + a->contents().left(30) + ")");
        s << " annots[" << kinds.join(", ") << "]";
        QStringList fields;
        for (const std::unique_ptr<Poppler::FormField> &f : p->formFields()) {
            QString v;
            if (f->type() == Poppler::FormField::FormText) v = static_cast<Poppler::FormFieldText *>(f.get())->text();
            else if (f->type() == Poppler::FormField::FormButton) v = static_cast<Poppler::FormFieldButton *>(f.get())->state() ? "on" : "off";
            else if (f->type() == Poppler::FormField::FormChoice) v = QString::number(static_cast<Poppler::FormFieldChoice *>(f.get())->currentChoices().value(0, -1));
            fields << f->name() + "=" + v;
        }
        if (!fields.isEmpty()) s << " fields[" << fields.join(", ") << "]";
        s << " text: " << p->text(QRectF()).simplified().left(100) << "\n";
    }
    return out;
}
