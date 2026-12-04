#include "export.h"

#include "board.h"

#include <QBuffer>
#include <QFile>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QSvgGenerator>
#include <QtEndian>
#include <cmath>

namespace Wb::Export
{
namespace
{
constexpr qreal kMargin = 24;

QSet<int> onlyFor(const Board &board, const Options &o)
{
    if (o.what == "selection") return QSet<int>(o.selection.begin(), o.selection.end());
    Q_UNUSED(board);
    return {};
}

quint32 crc32(const QByteArray &data)
{
    static quint32 table[256];
    static bool ready = false;
    if (!ready) {
        for (quint32 n = 0; n < 256; ++n) {
            quint32 c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[n] = c;
        }
        ready = true;
    }
    quint32 c = 0xFFFFFFFFu;
    for (char ch : data) c = table[(c ^ quint8(ch)) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

// Draws `area` of the board at `scale` onto any paint device
void draw(QPainter &p, const Board &board, const Options &o, const QRectF &area, qreal scale, const QSet<int> &only, bool chrome)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!o.transparent) p.fillRect(QRectF(0, 0, area.width() * scale, area.height() * scale), Renderer::paperColour(o.dark));
    p.scale(scale, scale);
    p.translate(-area.topLeft());
    p.setClipRect(area);
    Look look = o.look;
    look.darkPaper = o.dark;
    look.exporting = true;
    look.frameChrome = chrome;
    look.only = only;
    look.visible = QRectF();
    look.faded.clear();
    look.hidden.clear();
    look.hideTextOf = 0;
    look.zoom = 1;
    Renderer r;
    r.paint(&p, board, look);
}
}

QRectF area(const Board &board, const Options &o)
{
    if (o.what == "frames") {
        const QList<int> slides = board.slides();
        if (!slides.isEmpty()) return board.find(slides.first())->box;
    }
    QRectF r = board.contentBounds(onlyFor(board, o));
    if (r.isNull()) r = QRectF(0, 0, 320, 200);
    return r.adjusted(-kMargin, -kMargin, kMargin, kMargin);
}

QSize pixelSize(const Board &board, const Options &o)
{
    const QRectF a = area(board, o);
    const qreal s = o.format == "png" ? o.scale : 1;
    return QSize(int(std::ceil(a.width() * s)), int(std::ceil(a.height() * s)));
}

QImage render(const Board &board, const Options &o, qreal scale)
{
    const QRectF a = area(board, o);
    const QSize size(int(std::ceil(a.width() * scale)), int(std::ceil(a.height() * scale)));
    if (size.isEmpty() || qint64(size.width()) * size.height() > 250LL * 1000 * 1000) return {};
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    QSet<int> only = onlyFor(board, o);
    if (o.what == "frames" && !board.slides().isEmpty()) {
        const int f = board.slides().first();
        for (int id : board.ids()) if (id != f) only.insert(id);
    }
    draw(p, board, o, a, scale, only, o.what != "frames");
    p.end();
    return img;
}

QByteArray withBoard(const QByteArray &png, const QByteArray &boardJson)
{
    // A tEXt chunk ("ferrix-board", then the board compressed and in base64), before IEND
    const qsizetype iend = png.lastIndexOf("IEND");
    if (iend < 8) return png;
    QByteArray body = Board::pngKey().toLatin1() + '\0' + qCompress(boardJson, 9).toBase64();
    QByteArray chunk;
    quint8 len[4];
    qToBigEndian<quint32>(quint32(body.size()), len);
    chunk.append(reinterpret_cast<const char *>(len), 4);
    const QByteArray typed = QByteArray("tEXt") + body;
    chunk.append(typed);
    quint8 crc[4];
    qToBigEndian<quint32>(crc32(typed), crc);
    chunk.append(reinterpret_cast<const char *>(crc), 4);
    QByteArray out = png;
    out.insert(iend - 4, chunk);
    return out;
}

QString write(const Board &board, const Options &o, const QString &path)
{
    if (o.format == "png") {
        const QImage img = render(board, o, o.scale);
        if (img.isNull()) return QObject::tr("The picture would be too big. Try a smaller size.");
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        QImage out = img;
        out.setDotsPerMeterX(int(std::lround(3780 * o.scale)));
        out.setDotsPerMeterY(int(std::lround(3780 * o.scale)));
        if (!out.save(&buffer, "PNG")) return QObject::tr("The picture couldn't be made.");
        buffer.close();
        if (o.embed) {
            QSet<int> only;
            if (o.what == "selection") only = QSet<int>(o.selection.begin(), o.selection.end());
            data = withBoard(data, board.toJson(only));
        }
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit()) return f.errorString();
        return {};
    }
    if (o.format == "svg") {
        const QRectF a = area(board, o);
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        QSvgGenerator gen;
        gen.setOutputDevice(&buffer);
        gen.setSize(QSize(int(std::ceil(a.width())), int(std::ceil(a.height()))));
        gen.setViewBox(QRectF(0, 0, a.width(), a.height()));
        gen.setTitle(board.name());
        gen.setDescription(QStringLiteral("Ferrix Whiteboard"));
        gen.setResolution(96);
        QPainter p(&gen);
        draw(p, board, o, a, 1, onlyFor(board, o), true);
        p.end();
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(buffer.data()) < 0 || !f.commit()) return f.errorString();
        return {};
    }
    if (o.format == "pdf") {
        // One page per frame (in slide order), or one page for the board or selection
        QList<QPair<QRectF, QSet<int>>> pages;
        if (o.what == "frames" && !board.slides().isEmpty()) {
            for (int f : board.slides()) {
                QSet<int> only;
                for (int id : board.ids()) if (id != f) only.insert(id);
                pages << qMakePair(board.find(f)->box, only);
            }
        } else {
            pages << qMakePair(area(board, o), onlyFor(board, o));
        }
        QPdfWriter pdf(path);
        pdf.setResolution(96);
        pdf.setTitle(board.name());
        pdf.setCreator(QStringLiteral("Ferrix Whiteboard"));
        auto pageFor = [](const QRectF &r) { return QPageSize(QSizeF(r.width() * 0.75, r.height() * 0.75), QPageSize::Point, QString(), QPageSize::ExactMatch); };
        pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
        pdf.setPageSize(pageFor(pages.first().first));
        QPainter p;
        if (!p.begin(&pdf)) return QObject::tr("The PDF couldn't be written.");
        for (int i = 0; i < pages.size(); ++i) {
            if (i > 0) {
                pdf.setPageSize(pageFor(pages[i].first));
                pdf.newPage();
            }
            p.save();
            draw(p, board, o, pages[i].first, 1, pages[i].second, o.what != "frames");
            p.restore();
        }
        p.end();
        if (!QFile::exists(path)) return QObject::tr("The PDF couldn't be written.");
        return {};
    }
    return QObject::tr("Unknown format");
}

QString writePrint(const Board &board, const Options &o, const QString &path, const QPageLayout &paper)
{
    QList<QPair<QRectF, QSet<int>>> pages;
    if (!board.slides().isEmpty()) {
        for (int f : board.slides()) {
            QSet<int> only;
            for (int id : board.ids()) if (id != f) only.insert(id);
            pages << qMakePair(board.find(f)->box, only);
        }
    } else {
        Options whole = o;
        whole.what = QStringLiteral("board");
        pages << qMakePair(area(board, whole), onlyFor(board, whole));
    }
    QPdfWriter pdf(path);
    pdf.setResolution(300);
    pdf.setTitle(board.name());
    pdf.setCreator(QStringLiteral("Ferrix Whiteboard"));
    pdf.setPageLayout(paper);
    QPainter p;
    if (!p.begin(&pdf)) return QObject::tr("The pages couldn't be made.");
    // Paper is white: the board printed as on light paper, whatever the screen shows
    Options light = o;
    light.dark = false;
    light.transparent = true;
    const QRectF room(0, 0, pdf.width(), pdf.height());   // inside the margins
    for (int i = 0; i < pages.size(); ++i) {
        if (i > 0) pdf.newPage();
        const QRectF a = pages[i].first;
        if (!(a.width() > 0 && a.height() > 0)) continue;
        const qreal scale = qMin(room.width() / a.width(), room.height() / a.height());
        p.save();
        p.translate((room.width() - a.width() * scale) / 2, (room.height() - a.height() * scale) / 2);
        draw(p, board, light, a, scale, pages[i].second, false);
        p.restore();
    }
    p.end();
    return QFile::exists(path) ? QString() : QObject::tr("The pages couldn't be made.");
}
}
