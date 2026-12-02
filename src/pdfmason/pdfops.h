#pragma once
// Changes to a whole PDF file, made with qpdf on the file's bytes: pages
// (rotate, reorder, duplicate, delete, insert, extract, combine), drawn
// appearances for annotations, redacted pages replaced by pictures, and the
// steps of Finalize for sharing (flatten, remove hidden data, password).
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMap>
#include <QSizeF>
#include <QString>
#include <QVariantList>

namespace pdfops
{
struct Result
{
    QByteArray bytes;
    QString error;
    bool ok() const { return error.isEmpty(); }
};

/** Turn pages (0-based) by a multiple of 90 degrees, clockwise. */
Result rotate(const QByteArray &pdf, const QByteArray &password, const QList<int> &pages, int degrees);
/** The pages in a new order: indexes into the old pages. Left out = deleted, twice = duplicated. */
Result reorder(const QByteArray &pdf, const QByteArray &password, const QList<int> &order);
/** Insert all pages of another PDF before page `at` (pageCount appends). */
Result insert(const QByteArray &pdf, const QByteArray &password, const QByteArray &other, int at);
/** A new PDF of some pages. */
Result extract(const QByteArray &pdf, const QByteArray &password, const QList<int> &pages);
/** One PDF of several, in order. */
Result combine(const QList<QByteArray> &pdfs);
/** Give annotations that have no drawn appearance one, so every viewer (and flattening) shows them. */
Result addAppearances(const QByteArray &pdf, const QByteArray &password);
/**
 * Replace pages with pictures of themselves (redaction): the page's text,
 * drawings and annotations are gone; only the picture is left. sizes are
 * the pages' shown sizes in points. Also drops the accessibility tags, which
 * can hold a copy of the text.
 */
Result replaceWithImages(const QByteArray &pdf, const QByteArray &password, const QMap<int, QImage> &images,
                         const QMap<int, QSizeF> &sizes);

struct FinalizeOptions
{
    bool flatten = true;
    bool removeHiddenData = true;
    QByteArray appendPdf;          // e.g. a summary of comments, added at the end
    QString newPassword;           // AES-256 when set
};
Result finalize(const QByteArray &pdf, const QByteArray &password, const FinalizeOptions &options);

/** Pages of a PDF listing comments: rows of { page, kind, author, date, text }. */
QByteArray commentSummary(const QString &title, const QVariantList &rows);
/** A PDF with one picture per page (A4, fitted, turned to suit the picture). */
QByteArray fromImages(const QStringList &paths, QString *error);
/** Is this a PDF qpdf can read? Page count, or -1 with a reason. */
int pageCount(const QByteArray &pdf, const QByteArray &password, QString *error);
}
