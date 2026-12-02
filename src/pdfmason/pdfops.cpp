#include "pdfops.h"

#include <qpdf/Buffer.hh>
#include <qpdf/QPDF.hh>
#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFObjectHandle.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QPageLayout>
#include <QPainter>
#include <QPdfWriter>
#include <QSet>
#include <QTextDocument>
#include <QtMath>
#include <functional>
#include <set>

using QOH = QPDFObjectHandle;

namespace
{
QString tr(const char *text) { return QCoreApplication::translate("pdfops", text); }

void open(QPDF &q, const QByteArray &pdf, const QByteArray &password)
{
    q.setSuppressWarnings(true);
    q.processMemoryFile("document", pdf.constData(), size_t(pdf.size()), password.isEmpty() ? nullptr : password.constData());
}

QByteArray write(QPDF &q, const std::function<void(QPDFWriter &)> &configure = {})
{
    QPDFWriter w(q);
    w.setOutputMemory();
    if (configure) configure(w);
    w.write();
    std::shared_ptr<Buffer> buf = w.getBufferSharedPointer();
    return QByteArray(reinterpret_cast<const char *>(buf->getBuffer()), qsizetype(buf->getSize()));
}

QString describe(const std::exception &e)
{
    const QString what = QString::fromLocal8Bit(e.what());
    if (what.contains("password", Qt::CaseInsensitive)) return tr("The password isn't right.");
    return tr("The PDF couldn't be changed: %1").arg(what);
}

template <typename F> pdfops::Result guarded(F f)
{
    pdfops::Result r;
    try {
        r.bytes = f();
    } catch (const std::exception &e) {
        r.error = describe(e);
        r.bytes.clear();
    }
    return r;
}

// ---- numbers and colours for content streams --------------------------------
std::string num(double v)
{
    QByteArray s = QByteArray::number(v, 'f', 3);
    if (s.contains('.')) {
        while (s.endsWith('0')) s.chop(1);
        if (s.endsWith('.')) s.chop(1);
    }
    if (s == "-0") s = "0";
    return s.toStdString();
}

struct Rgb
{
    double r = 0, g = 0, b = 0;
    bool none = false;
};

Rgb colorOf(QOH dict, const char *key, Rgb fallback)
{
    QOH c = dict.getKey(key);
    if (!c.isArray()) return fallback;
    std::vector<double> v;
    for (int i = 0; i < c.getArrayNItems(); ++i) {
        QOH item = c.getArrayItem(i);
        if (item.isNumber()) v.push_back(item.getNumericValue());
    }
    Rgb rgb;
    if (v.empty()) rgb.none = true;
    else if (v.size() == 1) rgb.r = rgb.g = rgb.b = v[0];
    else if (v.size() == 3) { rgb.r = v[0]; rgb.g = v[1]; rgb.b = v[2]; }
    else if (v.size() == 4) {
        rgb.r = (1 - v[0]) * (1 - v[3]); rgb.g = (1 - v[1]) * (1 - v[3]); rgb.b = (1 - v[2]) * (1 - v[3]);
    } else return fallback;
    return rgb;
}

std::string rgbOp(const Rgb &c, bool stroke)
{
    return num(c.r) + " " + num(c.g) + " " + num(c.b) + (stroke ? " RG\n" : " rg\n");
}

double numberAt(QOH array, int i, double fallback = 0)
{
    if (!array.isArray() || i >= array.getArrayNItems()) return fallback;
    QOH o = array.getArrayItem(i);
    return o.isNumber() ? o.getNumericValue() : fallback;
}

QRectF rectOf(QOH dict)
{
    QOH r = dict.getKey("/Rect");
    const double x1 = numberAt(r, 0), y1 = numberAt(r, 1), x2 = numberAt(r, 2), y2 = numberAt(r, 3);
    return QRectF(QPointF(qMin(x1, x2), qMin(y1, y2)), QPointF(qMax(x1, x2), qMax(y1, y2)));
}

double borderWidth(QOH dict)
{
    QOH bs = dict.getKey("/BS");
    if (bs.isDictionary() && bs.getKey("/W").isNumber()) return bs.getKey("/W").getNumericValue();
    QOH border = dict.getKey("/Border");
    if (border.isArray() && border.getArrayNItems() >= 3) return numberAt(border, 2, 1);
    return 1;
}

// The quads of a text markup, as rectangles (any corner order).
QList<QRectF> quadRects(QOH dict)
{
    QList<QRectF> out;
    QOH q = dict.getKey("/QuadPoints");
    if (!q.isArray()) return out;
    const int n = q.getArrayNItems() / 8;
    for (int i = 0; i < n; ++i) {
        double minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9;
        for (int k = 0; k < 4; ++k) {
            const double x = numberAt(q, i * 8 + k * 2), y = numberAt(q, i * 8 + k * 2 + 1);
            minX = qMin(minX, x); maxX = qMax(maxX, x); minY = qMin(minY, y); maxY = qMax(maxY, y);
        }
        out << QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
    }
    return out;
}

std::string ellipse(const QRectF &r)
{
    const double k = 0.5523;
    const double cx = r.center().x(), cy = r.center().y(), rx = r.width() / 2, ry = r.height() / 2;
    std::string s;
    s += num(cx + rx) + " " + num(cy) + " m\n";
    s += num(cx + rx) + " " + num(cy + k * ry) + " " + num(cx + k * rx) + " " + num(cy + ry) + " " + num(cx) + " " + num(cy + ry) + " c\n";
    s += num(cx - k * rx) + " " + num(cy + ry) + " " + num(cx - rx) + " " + num(cy + k * ry) + " " + num(cx - rx) + " " + num(cy) + " c\n";
    s += num(cx - rx) + " " + num(cy - k * ry) + " " + num(cx - k * rx) + " " + num(cy - ry) + " " + num(cx) + " " + num(cy - ry) + " c\n";
    s += num(cx + k * rx) + " " + num(cy - ry) + " " + num(cx + rx) + " " + num(cy - k * ry) + " " + num(cx + rx) + " " + num(cy) + " c\n";
    return s;
}

// An arrow head at `tip`, pointing away from `from`.
std::string arrowHead(QPointF from, QPointF tip, double width, bool closed)
{
    const double len = 6 + 3 * width;
    const double angle = std::atan2(tip.y() - from.y(), tip.x() - from.x());
    const QPointF a(tip.x() - len * std::cos(angle - M_PI / 7), tip.y() - len * std::sin(angle - M_PI / 7));
    const QPointF b(tip.x() - len * std::cos(angle + M_PI / 7), tip.y() - len * std::sin(angle + M_PI / 7));
    std::string s = num(a.x()) + " " + num(a.y()) + " m " + num(tip.x()) + " " + num(tip.y()) + " l " + num(b.x()) + " " + num(b.y()) + " l";
    s += closed ? " b\n" : " S\n";
    return s;
}

// A drawn appearance for one annotation that has none, or false when the kind isn't one we draw.
bool giveAppearance(QPDF &q, QOH annot)
{
    const std::string type = annot.getKey("/Subtype").isName() ? annot.getKey("/Subtype").getName() : "";
    static const std::set<std::string> kinds{"/Ink", "/Square", "/Circle", "/Line", "/Highlight", "/Underline",
                                             "/StrikeOut", "/Squiggly", "/Text"};
    if (!kinds.count(type)) return false;
    QOH ap = annot.getKey("/AP");
    if (ap.isDictionary() && (ap.getKey("/N").isStream() || ap.getKey("/N").isDictionary())) return false;

    QRectF rect = rectOf(annot);
    if (rect.width() <= 0 || rect.height() <= 0) return false;
    const Rgb color = colorOf(annot, "/C", Rgb{});
    const double width = borderWidth(annot);
    const double opacity = annot.getKey("/CA").isNumber() ? annot.getKey("/CA").getNumericValue() : 1.0;
    bool multiply = false;
    std::string s;

    if (type == "/Ink") {
        s += "1 J 1 j " + num(width) + " w\n" + rgbOp(color, true);
        QOH list = annot.getKey("/InkList");
        for (int i = 0; list.isArray() && i < list.getArrayNItems(); ++i) {
            QOH path = list.getArrayItem(i);
            const int n = path.isArray() ? path.getArrayNItems() / 2 : 0;
            for (int k = 0; k < n; ++k)
                s += num(numberAt(path, 2 * k)) + " " + num(numberAt(path, 2 * k + 1)) + (k == 0 ? " m\n" : " l\n");
            if (n == 1) s += num(numberAt(path, 0) + 0.01) + " " + num(numberAt(path, 1)) + " l\n";
            if (n > 0) s += "S\n";
        }
    } else if (type == "/Square" || type == "/Circle") {
        QRectF r = rect.adjusted(width / 2, width / 2, -width / 2, -width / 2);
        QOH rd = annot.getKey("/RD");
        if (rd.isArray() && rd.getArrayNItems() == 4)
            r = rect.adjusted(numberAt(rd, 0) + width / 2, numberAt(rd, 3) + width / 2, -numberAt(rd, 2) - width / 2, -numberAt(rd, 1) - width / 2);
        const Rgb fill = colorOf(annot, "/IC", Rgb{0, 0, 0, true});
        if (!fill.none) s += rgbOp(fill, false);
        if (!color.none) s += num(width) + " w\n" + rgbOp(color, true);
        s += type == "/Square" ? num(r.x()) + " " + num(r.y()) + " " + num(r.width()) + " " + num(r.height()) + " re\n" : ellipse(r);
        s += !fill.none && !color.none ? "B\n" : (!fill.none ? "f\n" : "S\n");
    } else if (type == "/Line") {
        QOH l = annot.getKey("/L");
        const QPointF a(numberAt(l, 0), numberAt(l, 1)), b(numberAt(l, 2), numberAt(l, 3));
        s += "1 J 1 j " + num(width) + " w\n" + rgbOp(color, true) + rgbOp(color, false);
        s += num(a.x()) + " " + num(a.y()) + " m " + num(b.x()) + " " + num(b.y()) + " l S\n";
        QOH le = annot.getKey("/LE");
        auto ending = [&](int i) { QOH e = le.isArray() && le.getArrayNItems() > i ? le.getArrayItem(i) : QOH(); return e.isName() ? e.getName() : std::string(); };
        const std::string start = ending(0), end = ending(1);
        if (end == "/OpenArrow" || end == "/ClosedArrow") s += arrowHead(a, b, width, end == "/ClosedArrow");
        if (start == "/OpenArrow" || start == "/ClosedArrow") s += arrowHead(b, a, width, start == "/ClosedArrow");
    } else if (type == "/Highlight") {
        multiply = true;
        s += rgbOp(color, false);
        for (const QRectF &r : quadRects(annot))
            s += num(r.x()) + " " + num(r.y()) + " " + num(r.width()) + " " + num(r.height()) + " re f\n";
    } else if (type == "/Underline" || type == "/StrikeOut" || type == "/Squiggly") {
        s += rgbOp(color, true);
        for (const QRectF &r : quadRects(annot)) {
            const double lw = qMax(0.6, r.height() * 0.07);
            s += num(lw) + " w\n";
            if (type == "/Squiggly") {
                const double y = r.y() + lw, step = qMax(1.5, r.height() * 0.12);
                s += num(r.x()) + " " + num(y) + " m\n";
                int i = 0;
                for (double x = r.x() + step; x <= r.right(); x += step, ++i)
                    s += num(x) + " " + num(y + (i % 2 ? 0 : step)) + " l\n";
                s += "S\n";
            } else {
                const double y = type == "/Underline" ? r.y() + lw : r.center().y();
                s += num(r.x()) + " " + num(y) + " m " + num(r.right()) + " " + num(y) + " l S\n";
            }
        }
    } else if (type == "/Text") {
        // A sticky note: a small folded note in the annotation's colour.
        const Rgb fill = color.none ? Rgb{1, 0.9, 0.55} : color;
        const double sz = qMin(20.0, qMin(rect.width(), rect.height()));
        const double x = rect.x(), y = rect.bottom() - sz;
        s += rgbOp(fill, false) + "0.45 0.33 0.05 RG 0.8 w\n";
        s += num(x + 0.5) + " " + num(y + 0.5) + " " + num(sz - 1) + " " + num(sz - 1) + " re B\n";
        for (int i = 1; i <= 3; ++i) {
            const double ly = y + sz - 1 - i * sz / 4.6;
            s += num(x + sz * 0.2) + " " + num(ly) + " m " + num(x + sz * (i == 3 ? 0.55 : 0.8)) + " " + num(ly) + " l S\n";
        }
    }

    QOH resources = QOH::newDictionary();
    if (opacity < 0.999 || multiply) {
        QOH gs = QOH::newDictionary();
        gs.replaceKey("/CA", QOH::newReal(opacity, 3));
        gs.replaceKey("/ca", QOH::newReal(opacity, 3));
        if (multiply) gs.replaceKey("/BM", QOH::newName("/Multiply"));
        QOH ext = QOH::newDictionary();
        ext.replaceKey("/GS0", gs);
        resources.replaceKey("/ExtGState", ext);
        s = "/GS0 gs\n" + s;
    }
    QOH stream = QOH::newStream(&q, s);
    QOH dict = stream.getDict();
    dict.replaceKey("/Type", QOH::newName("/XObject"));
    dict.replaceKey("/Subtype", QOH::newName("/Form"));
    dict.replaceKey("/BBox", QOH::newArray(QOH::Rectangle(rect.x(), rect.y(), rect.right(), rect.bottom())));
    dict.replaceKey("/Resources", resources);
    QOH apDict = QOH::newDictionary();
    apDict.replaceKey("/N", stream);
    annot.replaceKey("/AP", apDict);
    // Shown when printed, too
    const int flags = annot.getKey("/F").isInteger() ? int(annot.getKey("/F").getIntValue()) : 0;
    if (!(flags & 4)) annot.replaceKey("/F", QOH::newInteger(flags | 4));
    return true;
}

void addAppearancesTo(QPDF &q)
{
    for (QPDFPageObjectHelper &page : QPDFPageDocumentHelper(q).getAllPages()) {
        QOH annots = page.getObjectHandle().getKey("/Annots");
        for (int i = 0; annots.isArray() && i < annots.getArrayNItems(); ++i) {
            QOH a = annots.getArrayItem(i);
            if (a.isDictionary()) giveAppearance(q, a);
        }
    }
}

// Form fields whose widgets are no longer on any page go too.
void pruneFields(QPDF &q)
{
    QOH acro = q.getRoot().getKey("/AcroForm");
    if (!acro.isDictionary()) return;
    QSet<QPair<int, int>> onPages;
    for (QPDFPageObjectHelper &page : QPDFPageDocumentHelper(q).getAllPages()) {
        QOH annots = page.getObjectHandle().getKey("/Annots");
        for (int i = 0; annots.isArray() && i < annots.getArrayNItems(); ++i) {
            const QPDFObjGen og = annots.getArrayItem(i).getObjGen();
            onPages.insert({og.getObj(), og.getGen()});
        }
    }
    std::function<bool(QOH)> keep = [&](QOH field) -> bool {
        if (!field.isDictionary()) return false;
        QOH kids = field.getKey("/Kids");
        if (!kids.isArray()) {
            const QPDFObjGen og = field.getObjGen();
            return onPages.contains({og.getObj(), og.getGen()});
        }
        std::vector<QOH> kept;
        for (int i = 0; i < kids.getArrayNItems(); ++i)
            if (keep(kids.getArrayItem(i))) kept.push_back(kids.getArrayItem(i));
        field.replaceKey("/Kids", QOH::newArray(kept));
        return !kept.empty();
    };
    QOH fields = acro.getKey("/Fields");
    if (!fields.isArray()) return;
    std::vector<QOH> kept;
    for (int i = 0; i < fields.getArrayNItems(); ++i)
        if (keep(fields.getArrayItem(i))) kept.push_back(fields.getArrayItem(i));
    acro.replaceKey("/Fields", QOH::newArray(kept));
}
}

namespace pdfops
{
Result rotate(const QByteArray &pdf, const QByteArray &password, const QList<int> &pages, int degrees)
{
    return guarded([&] {
        QPDF q;
        open(q, pdf, password);
        std::vector<QPDFPageObjectHelper> all = QPDFPageDocumentHelper(q).getAllPages();
        for (int i : pages)
            if (i >= 0 && i < int(all.size())) all[size_t(i)].rotatePage(((degrees % 360) + 360) % 360, true);
        return write(q);
    });
}

Result reorder(const QByteArray &pdf, const QByteArray &password, const QList<int> &order)
{
    return guarded([&] {
        QPDF q;
        open(q, pdf, password);
        QPDFPageDocumentHelper dh(q);
        std::vector<QPDFPageObjectHelper> all = dh.getAllPages();
        std::vector<QPDFPageObjectHelper> wanted;
        std::vector<bool> used(all.size(), false);
        for (int i : order) {
            if (i < 0 || i >= int(all.size())) continue;
            if (!used[size_t(i)]) { wanted.push_back(all[size_t(i)]); used[size_t(i)] = true; }
            else wanted.push_back(all[size_t(i)].shallowCopyPage());
        }
        if (wanted.empty()) throw std::runtime_error("a PDF needs at least one page");
        for (QPDFPageObjectHelper &p : all) dh.removePage(p);
        for (QPDFPageObjectHelper &p : wanted) dh.addPage(p, false);
        pruneFields(q);
        return write(q);
    });
}

Result insert(const QByteArray &pdf, const QByteArray &password, const QByteArray &other, int at)
{
    return guarded([&] {
        QPDF q, o;
        open(q, pdf, password);
        open(o, other, {});
        QPDFPageDocumentHelper dh(q);
        std::vector<QPDFPageObjectHelper> mine = dh.getAllPages();
        std::vector<QPDFPageObjectHelper> theirs = QPDFPageDocumentHelper(o).getAllPages();
        const bool append = at >= int(mine.size());
        for (QPDFPageObjectHelper &p : theirs) {
            if (append || mine.empty()) dh.addPage(p, false);
            else dh.addPageAt(p, true, mine[size_t(qMax(0, at))]);
        }
        return write(q);
    });
}

Result extract(const QByteArray &pdf, const QByteArray &password, const QList<int> &pages)
{
    return guarded([&] {
        QPDF q, out;
        open(q, pdf, password);
        out.emptyPDF();
        std::vector<QPDFPageObjectHelper> all = QPDFPageDocumentHelper(q).getAllPages();
        QPDFPageDocumentHelper dh(out);
        for (int i : pages)
            if (i >= 0 && i < int(all.size())) dh.addPage(all[size_t(i)], false);
        return write(out);
    });
}

Result combine(const QList<QByteArray> &pdfs)
{
    return guarded([&] {
        QPDF out;
        out.emptyPDF();
        QPDFPageDocumentHelper dh(out);
        std::vector<std::unique_ptr<QPDF>> sources;
        for (const QByteArray &pdf : pdfs) {
            auto q = std::make_unique<QPDF>();
            open(*q, pdf, {});
            for (QPDFPageObjectHelper &p : QPDFPageDocumentHelper(*q).getAllPages()) dh.addPage(p, false);
            sources.push_back(std::move(q));
        }
        return write(out);
    });
}

Result addAppearances(const QByteArray &pdf, const QByteArray &password)
{
    return guarded([&] {
        QPDF q;
        open(q, pdf, password);
        addAppearancesTo(q);
        return write(q);
    });
}

Result replaceWithImages(const QByteArray &pdf, const QByteArray &password, const QMap<int, QImage> &images,
                         const QMap<int, QSizeF> &sizes)
{
    return guarded([&] {
        QPDF q;
        open(q, pdf, password);
        QPDFPageDocumentHelper dh(q);
        dh.pushInheritedAttributesToPage();
        std::vector<QPDFPageObjectHelper> all = dh.getAllPages();
        for (auto it = images.cbegin(); it != images.cend(); ++it) {
            const int i = it.key();
            if (i < 0 || i >= int(all.size())) continue;
            const QImage img = it.value().convertToFormat(QImage::Format_RGB888);
            const QSizeF size = sizes.value(i);
            std::string data;
            data.reserve(size_t(img.width()) * size_t(img.height()) * 3);
            for (int y = 0; y < img.height(); ++y)
                data.append(reinterpret_cast<const char *>(img.constScanLine(y)), size_t(img.width()) * 3);
            QOH image = QOH::newStream(&q, data);
            QOH idict = image.getDict();
            idict.replaceKey("/Type", QOH::newName("/XObject"));
            idict.replaceKey("/Subtype", QOH::newName("/Image"));
            idict.replaceKey("/Width", QOH::newInteger(img.width()));
            idict.replaceKey("/Height", QOH::newInteger(img.height()));
            idict.replaceKey("/ColorSpace", QOH::newName("/DeviceRGB"));
            idict.replaceKey("/BitsPerComponent", QOH::newInteger(8));
            QOH contents = QOH::newStream(&q, "q " + num(size.width()) + " 0 0 " + num(size.height()) + " 0 0 cm /Im0 Do Q\n");
            QOH xobjects = QOH::newDictionary();
            xobjects.replaceKey("/Im0", image);
            QOH resources = QOH::newDictionary();
            resources.replaceKey("/XObject", xobjects);

            QOH page = all[size_t(i)].getObjectHandle();
            for (const std::string &key : page.getKeys())
                if (key != "/Type" && key != "/Parent") page.removeKey(key);
            page.replaceKey("/MediaBox", QOH::newArray(QOH::Rectangle(0, 0, size.width(), size.height())));
            page.replaceKey("/Resources", resources);
            page.replaceKey("/Contents", contents);
        }
        // Tags can repeat a page's text (alternate text, actual text).
        QOH root = q.getRoot();
        root.removeKey("/StructTreeRoot");
        root.removeKey("/MarkInfo");
        for (QPDFPageObjectHelper &p : all) p.getObjectHandle().removeKey("/StructParents");
        pruneFields(q);
        return write(q);
    });
}

Result finalize(const QByteArray &pdf, const QByteArray &password, const FinalizeOptions &options)
{
    return guarded([&] {
        QPDF q;
        open(q, pdf, password);
        addAppearancesTo(q);
        QOH root = q.getRoot();
        QPDFPageDocumentHelper dh(q);
        if (options.flatten) {
            QPDFAcroFormDocumentHelper(q).generateAppearancesIfNeeded();
            dh.flattenAnnotations();
            // What couldn't be drawn into the page (pop-ups, anything without
            // an appearance) goes; links stay so the document still works.
            for (QPDFPageObjectHelper &p : dh.getAllPages()) {
                QOH page = p.getObjectHandle();
                QOH annots = page.getKey("/Annots");
                if (!annots.isArray()) continue;
                std::vector<QOH> kept;
                for (int i = 0; i < annots.getArrayNItems(); ++i) {
                    QOH a = annots.getArrayItem(i);
                    if (a.isDictionary() && a.getKey("/Subtype").isName() && a.getKey("/Subtype").getName() == "/Link")
                        kept.push_back(a);
                }
                if (kept.empty()) page.removeKey("/Annots");
                else page.replaceKey("/Annots", QOH::newArray(kept));
            }
            root.removeKey("/AcroForm");
        }
        if (options.removeHiddenData) {
            q.getTrailer().removeKey("/Info");
            root.removeKey("/Metadata");
            root.removeKey("/PieceInfo");
            root.removeKey("/AA");
            root.removeKey("/OpenAction");
            QOH names = root.getKey("/Names");
            if (names.isDictionary()) {
                names.removeKey("/EmbeddedFiles");
                names.removeKey("/JavaScript");
            }
            for (QPDFPageObjectHelper &p : dh.getAllPages()) {
                QOH page = p.getObjectHandle();
                page.removeKey("/Metadata");
                page.removeKey("/PieceInfo");
                page.removeKey("/Thumb");
                page.removeKey("/AA");
            }
        }
        QPDF extra;
        if (!options.appendPdf.isEmpty()) {
            open(extra, options.appendPdf, {});
            for (QPDFPageObjectHelper &p : QPDFPageDocumentHelper(extra).getAllPages()) dh.addPage(p, false);
        }
        const std::string pw = options.newPassword.toStdString();
        return write(q, [&](QPDFWriter &w) {
            if (!pw.empty())
                w.setR6EncryptionParameters(pw.c_str(), pw.c_str(), true, true, true, true, true, true, qpdf_r3p_full, true);
        });
    });
}

QByteArray commentSummary(const QString &title, const QVariantList &rows)
{
    QString html = QStringLiteral("<h2>%1</h2><p style='color:#555'>%2</p>")
                       .arg(tr("Comments").toHtmlEscaped(), title.toHtmlEscaped());
    if (rows.isEmpty()) html += "<p>" + tr("This document has no comments.").toHtmlEscaped() + "</p>";
    html += QStringLiteral("<table width='100%' cellspacing='0' cellpadding='5' border='0'>");
    for (const QVariant &v : rows) {
        const QVariantMap r = v.toMap();
        QString who = r.value("author").toString();
        const QString when = r.value("date").toString();
        if (!when.isEmpty()) who += (who.isEmpty() ? "" : " · ") + when;
        html += QStringLiteral("<tr><td width='18%' valign='top'><b>%1</b><br/><span style='color:#555'>%2</span></td>"
                               "<td valign='top'>%3<br/><span style='color:#555'>%4</span></td></tr>")
                    .arg(tr("Page %1").arg(r.value("page").toInt() + 1).toHtmlEscaped(), r.value("kind").toString().toHtmlEscaped(),
                         r.value("text").toString().toHtmlEscaped().replace('\n', "<br/>"), who.toHtmlEscaped());
    }
    html += QStringLiteral("</table>");
    QTextDocument doc;
    QFont font(QStringLiteral("DejaVu Sans"));
    font.setPointSizeF(10);
    doc.setDefaultFont(font);
    doc.setHtml(html);
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buffer);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageMargins(QMarginsF(18, 18, 18, 18), QPageLayout::Millimeter);
        writer.setTitle(tr("Comments"));
        writer.setCreator(QStringLiteral("PDFMason"));
        doc.print(&writer);
    }
    return buffer.data();
}

QByteArray fromImages(const QStringList &paths, QString *error)
{
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    int pages = 0;
    {
        QPdfWriter writer(&buffer);
        writer.setCreator(QStringLiteral("PDFMason"));
        writer.setResolution(300);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setPageMargins(QMarginsF(0, 0, 0, 0));
        QPainter painter;
        for (const QString &path : paths) {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const QImage image = reader.read();
            if (image.isNull()) {
                if (error) *error = tr("“%1” isn't a picture PDFMason can read.").arg(QFileInfo(path).fileName());
                continue;
            }
            writer.setPageOrientation(image.width() > image.height() ? QPageLayout::Landscape : QPageLayout::Portrait);
            if (pages == 0) painter.begin(&writer);
            else writer.newPage();
            const QRectF area(0, 0, writer.width(), writer.height());
            QSizeF s = image.size().toSizeF();
            s.scale(area.size(), Qt::KeepAspectRatio);
            const QRectF target(area.center().x() - s.width() / 2, area.center().y() - s.height() / 2, s.width(), s.height());
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            painter.drawImage(target, image);
            ++pages;
        }
        if (painter.isActive()) painter.end();
    }
    if (pages == 0) return {};
    return buffer.data();
}

int pageCount(const QByteArray &pdf, const QByteArray &password, QString *error)
{
    try {
        QPDF q;
        open(q, pdf, password);
        return int(QPDFPageDocumentHelper(q).getAllPages().size());
    } catch (const std::exception &e) {
        if (error) *error = describe(e);
        return -1;
    }
}
}
