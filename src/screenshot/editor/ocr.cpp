#include "ocr.h"

#include <QDir>
#include <QFutureWatcher>
#include <QImageReader>
#include <QtConcurrent>
#include <memory>
#include <tesseract/baseapi.h>
#include <tesseract/ocrclass.h>
#include <tesseract/resultiterator.h>

namespace
{
struct Answer {
    QVariantList lines;
    QString error;
};

bool cancelHook(void *flag, int)
{
    return flag && static_cast<const std::atomic_bool *>(flag)->load();
}

QString takeText(char *raw)
{
    // Tesseract hands out new[]-allocated strings
    const QString s = raw ? QString::fromUtf8(raw) : QString();
    delete[] raw;
    return s;
}
}

Ocr::Ocr(QObject *parent) : QObject(parent)
{
    // One at a time: a second request cancels the first anyway
    m_pool.setMaxThreadCount(1);
}

Ocr::~Ocr()
{
    if (m_cancel) m_cancel->store(true);
    m_pool.waitForDone();
}

void Ocr::setBusy(bool on)
{
    if (on == m_busy) return;
    m_busy = on;
    emit busyChanged();
}

void Ocr::cancel()
{
    if (m_cancel) m_cancel->store(true);
    ++m_job;
    setBusy(false);
}

void Ocr::recognizeFile(const QString &path, const QString &lang)
{
    QImageReader reader(path.startsWith("file:") ? QUrl(path).toLocalFile() : path);
    reader.setAutoTransform(true);
    const QImage img = reader.read();
    if (img.isNull()) {
        m_error = tr("The picture couldn't be read.");
        emit errorChanged();
        emit failed(m_error);
        return;
    }
    recognize(img, lang);
}

void Ocr::recognize(const QImage &image, QString lang)
{
    if (m_cancel) m_cancel->store(true);
    const int job = ++m_job;
    auto flag = std::make_shared<std::atomic_bool>(false);
    m_cancel = flag;
    if (lang.isEmpty()) lang = QStringLiteral("eng");
    setBusy(true);
    auto *watcher = new QFutureWatcher<Answer>(this);
    connect(watcher, &QFutureWatcher<Answer>::finished, this, [this, watcher, job] {
        const Answer a = watcher->result();
        watcher->deleteLater();
        if (job != m_job) return;   // a newer request took over
        setBusy(false);
        if (m_error != a.error) {
            m_error = a.error;
            emit errorChanged();
        }
        if (!a.error.isEmpty()) emit failed(a.error);
        else emit done(a.lines);
    });
    watcher->setFuture(QtConcurrent::run(&m_pool, [image, lang, flag] {
        Answer a;
        a.lines = recognizeNow(image, lang, &a.error, flag.get());
        return a;
    }));
}

QVariantList Ocr::recognizeNow(const QImage &input, const QString &lang, QString *error, const std::atomic_bool *cancelled)
{
    if (input.isNull()) {
        if (error) *error = tr("There's no picture to read.");
        return {};
    }
    // Screen text is small for Tesseract, which is tuned for scanned pages:
    // doubled, grey, and dark pages turned light, it reads far more of it.
    QImage img = input.convertToFormat(QImage::Format_Grayscale8);
    const int scale = (img.width() * 2 <= 7000 && img.height() * 2 <= 7000) ? 2 : 1;
    if (scale > 1) img = img.scaled(img.size() * scale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    quint64 sum = 0;
    for (int y = 0; y < img.height(); y += 4) {
        const uchar *row = img.constScanLine(y);
        for (int x = 0; x < img.width(); x += 4) sum += row[x];
    }
    const quint64 samples = quint64((img.height() + 3) / 4) * quint64((img.width() + 3) / 4);
    const bool dark = samples && sum / samples < 110;

    // One reading of the picture, dark-on-light as Tesseract wants it
    auto pass = [&](const QImage &page) -> QVariantList {
        tesseract::TessBaseAPI api;
        if (api.Init(nullptr, lang.toUtf8().constData(), tesseract::OEM_LSTM_ONLY) != 0) {
            if (error) *error = tr("Text in %1 can't be read: its Tesseract data isn't installed.").arg(languageName(lang));
            return {};
        }
        api.SetPageSegMode(tesseract::PSM_AUTO);
        // Keeps the gaps in columns (terminal output, tables) as spaces
        api.SetVariable("preserve_interword_spaces", "1");
        api.SetImage(page.constBits(), page.width(), page.height(), 1, int(page.bytesPerLine()));
        api.SetSourceResolution(96 * scale * 2);
        tesseract::ETEXT_DESC monitor;
        monitor.cancel = &cancelHook;
        monitor.cancel_this = const_cast<std::atomic_bool *>(cancelled);
        if (api.Recognize(&monitor) != 0) {
            if (error && !(cancelled && cancelled->load())) *error = tr("Tesseract couldn't read this picture.");
            return {};
        }
        if (cancelled && cancelled->load()) return {};

        QVariantList lines;
        std::unique_ptr<tesseract::ResultIterator> it(api.GetIterator());
        if (!it) return lines;
        QVariantMap line;
        QVariantList words;
        qreal confSum = 0;
        auto flush = [&] {
            if (!words.isEmpty() && !line.value("text").toString().isEmpty()) {
                const qreal conf = confSum / words.size();
                // Icons and lines read as stray marks come out with very low confidence
                if (conf >= 35) {
                    line["words"] = words;
                    line["conf"] = conf;
                    lines << line;
                }
            }
            line.clear();
            words.clear();
            confSum = 0;
        };
        const qreal s = scale;
        do {
            if (it->Empty(tesseract::RIL_WORD)) continue;
            if (it->IsAtBeginningOf(tesseract::RIL_TEXTLINE)) {
                flush();
                int l, t, r, b;
                it->BoundingBox(tesseract::RIL_TEXTLINE, &l, &t, &r, &b);
                QString text = takeText(it->GetUTF8Text(tesseract::RIL_TEXTLINE));
                while (text.endsWith('\n') || text.endsWith('\r') || text.endsWith(' ')) text.chop(1);
                line = QVariantMap{{"text", text}, {"x", l / s}, {"y", t / s}, {"w", (r - l) / s}, {"h", (b - t) / s}};
            }
            int l, t, r, b;
            it->BoundingBox(tesseract::RIL_WORD, &l, &t, &r, &b);
            const qreal conf = it->Confidence(tesseract::RIL_WORD);
            words << QVariantMap{{"text", takeText(it->GetUTF8Text(tesseract::RIL_WORD))},
                                 {"x", l / s}, {"y", t / s}, {"w", (r - l) / s}, {"h", (b - t) / s}, {"conf", conf}};
            confSum += conf;
        } while (it->Next(tesseract::RIL_WORD));
        flush();
        return lines;
    };

    // Whether the page counts as dark is a guess from its average: a light
    // window beside a large dark area (a protected window drawn black, a dark
    // wallpaper) can tip it the wrong way. When the first reading finds
    // nothing, read it the other way round.
    QImage inverted = img;
    inverted.invertPixels();
    QVariantList lines = pass(dark ? inverted : img);
    if (lines.isEmpty() && !(error && !error->isEmpty()) && !(cancelled && cancelled->load()))
        lines = pass(dark ? img : inverted);

    // Top to bottom as the picture shows them (Tesseract's own order follows
    // its text blocks, which jumps around a screenshot); lines side by side
    // on one row go left to right
    std::stable_sort(lines.begin(), lines.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("y").toDouble() < b.toMap().value("y").toDouble();
    });
    for (int start = 0; start < lines.size();) {
        const QVariantMap first = lines[start].toMap();
        const qreal mid = first.value("y").toDouble() + first.value("h").toDouble() / 2;
        int end = start + 1;
        while (end < lines.size() && lines[end].toMap().value("y").toDouble() < mid) ++end;
        std::stable_sort(lines.begin() + start, lines.begin() + end, [](const QVariant &a, const QVariant &b) {
            return a.toMap().value("x").toDouble() < b.toMap().value("x").toDouble();
        });
        start = end;
    }
    return lines;
}

QStringList Ocr::languages()
{
    QStringList dirs;
    const QString prefix = qEnvironmentVariable("TESSDATA_PREFIX");
    if (!prefix.isEmpty()) dirs << prefix;
    const QDir share(QStringLiteral("/usr/share/tesseract-ocr"));
    for (const QString &v : share.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
        dirs << share.filePath(v + "/tessdata");
    QStringList codes;
    for (const QString &d : dirs) {
        for (const QString &f : QDir(d).entryList({"*.traineddata"}, QDir::Files, QDir::Name)) {
            const QString code = f.chopped(12);
            // osd finds the page's orientation and equ maths; neither is a language
            if (code != "osd" && code != "equ" && !codes.contains(code)) codes << code;
        }
        if (!codes.isEmpty()) break;
    }
    return codes;
}

QString Ocr::languageName(const QString &code)
{
    static const QHash<QString, QString> names{
        {"eng", "English"}, {"deu", "German"}, {"fra", "French"}, {"spa", "Spanish"}, {"ita", "Italian"},
        {"por", "Portuguese"}, {"nld", "Dutch"}, {"swe", "Swedish"}, {"nor", "Norwegian"}, {"dan", "Danish"},
        {"fin", "Finnish"}, {"pol", "Polish"}, {"ces", "Czech"}, {"slk", "Slovak"}, {"hun", "Hungarian"},
        {"ron", "Romanian"}, {"tur", "Turkish"}, {"ell", "Greek"}, {"rus", "Russian"}, {"ukr", "Ukrainian"},
        {"bul", "Bulgarian"}, {"srp", "Serbian"}, {"hrv", "Croatian"}, {"slv", "Slovenian"}, {"est", "Estonian"},
        {"lav", "Latvian"}, {"lit", "Lithuanian"}, {"ara", "Arabic"}, {"heb", "Hebrew"}, {"fas", "Persian"},
        {"hin", "Hindi"}, {"ben", "Bengali"}, {"tha", "Thai"}, {"vie", "Vietnamese"}, {"ind", "Indonesian"},
        {"msa", "Malay"}, {"jpn", "Japanese"}, {"kor", "Korean"}, {"chi_sim", "Chinese (Simplified)"},
        {"chi_tra", "Chinese (Traditional)"}, {"cat", "Catalan"}, {"eus", "Basque"}, {"glg", "Galician"},
        {"isl", "Icelandic"}, {"gle", "Irish"}, {"cym", "Welsh"}, {"lat", "Latin"}, {"urd", "Urdu"}, {"pus", "Pashto"},
    };
    return names.value(code, code);
}

QString Ocr::joinLines(const QVariantList &lines, int from, int to)
{
    if (to < 0 || to >= lines.size()) to = int(lines.size()) - 1;
    QStringList out;
    for (int i = std::max(0, from); i <= to; ++i) out << lines[i].toMap().value("text").toString();
    return out.join('\n');
}
