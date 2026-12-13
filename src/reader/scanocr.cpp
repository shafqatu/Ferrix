#include "scanocr.h"

#include <tesseract/baseapi.h>
#include <tesseract/renderer.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

#include <memory>

namespace
{
QString tr(const char *text) { return QCoreApplication::translate("scanocr", text); }

// Where Debian keeps Tesseract's data (tessdata, with pdf.ttf for its PDFs)
QString dataDir()
{
    for (const char *d : {"/usr/share/tesseract-ocr/5/tessdata", "/usr/share/tesseract-ocr/4.00/tessdata", "/usr/share/tessdata"})
        if (QFile::exists(QString::fromLatin1(d) + "/pdf.ttf")) return QString::fromLatin1(d);
    return {};
}
}

namespace scanocr
{
bool hasLanguage(const QString &language)
{
    const QString d = dataDir();
    if (d.isEmpty() || language.isEmpty()) return false;
    for (const QString &one : language.split(QLatin1Char('+')))   // "urd+eng": each of them
        if (!QFile::exists(d + "/" + one + ".traineddata")) return false;
    return true;
}

QString readingLanguages()
{
    // The person's languages first (LANGUAGE, as the shell sets it), then
    // English, which most pages have some of
    QStringList want;
    const QString langs = qEnvironmentVariable("LANGUAGE") + QLatin1Char(':') + qEnvironmentVariable("LANG");
    for (const QString &l : langs.split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
        const QString code = l.section(QLatin1Char('_'), 0, 0).section(QLatin1Char('.'), 0, 0);
        const QString t = code == QLatin1String("ur") ? QStringLiteral("urd") : code == QLatin1String("ps") ? QStringLiteral("pus") : QString();
        if (!t.isEmpty() && !want.contains(t) && hasLanguage(t)) want << t;
    }
    want << QStringLiteral("eng");
    return want.join(QLatin1Char('+'));
}

QByteArray textLayer(const QList<Page> &pages, const QString &language, const std::function<void(int)> &progress,
                     const std::atomic<bool> *cancelled, QString *error)
{
    const QString data = dataDir();
    if (data.isEmpty() || !hasLanguage(language)) {
        if (error) *error = tr("Text can't be read: Tesseract's data for this language isn't installed.");
        return {};
    }
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        if (error) *error = tr("There's no room to read the text.");
        return {};
    }
    const QByteArray base = QFile::encodeName(tmp.filePath("text"));
    const QByteArray dataBytes = QFile::encodeName(data);
    tesseract::TessBaseAPI api;
    if (api.Init(dataBytes.constData(), language.toUtf8().constData(), tesseract::OEM_LSTM_ONLY) != 0) {
        if (error) *error = tr("Tesseract couldn't start.");
        return {};
    }
    // Text only: the pages' pictures are already in the scan's own PDF
    auto renderer = std::make_unique<tesseract::TessPDFRenderer>(base.constData(), dataBytes.constData(), true);
    if (!renderer->BeginDocument("Scan")) {
        if (error) *error = tr("The text couldn't be written.");
        return {};
    }
    for (int i = 0; i < pages.size(); ++i) {
        if (cancelled && cancelled->load()) return {};
        if (progress) progress(i);
        // Dark text on light, eight bits a pixel, as Tesseract wants it
        QImage img(pages[i].imagePath);
        if (img.isNull()) {
            if (error) *error = tr("A scanned page couldn't be read.");
            return {};
        }
        img = img.convertToFormat(QImage::Format_Grayscale8);
        api.SetImage(img.constBits(), img.width(), img.height(), 1, int(img.bytesPerLine()));
        api.SetSourceResolution(pages[i].dpi > 0 ? pages[i].dpi : 300);
        if (api.Recognize(nullptr) != 0 || !renderer->AddImage(&api)) {
            if (error) *error = tr("Tesseract couldn't read page %1.").arg(i + 1);
            return {};
        }
        api.Clear();
    }
    renderer->EndDocument();
    renderer.reset();
    QFile f(tmp.filePath("text.pdf"));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = tr("The text couldn't be written.");
        return {};
    }
    return f.readAll();
}
}
