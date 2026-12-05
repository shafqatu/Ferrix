#pragma once
// What kind of thing a file is, from its name: what the box shows beside it
// (PDF, Spreadsheet, Photo…), which filter finds it (kind:pdf) and which of
// the sealed reader's readers reads it. Header only.
#include <QHash>
#include <QString>

namespace kinds
{
struct Kind
{
    const char *reader;   // text, markdown, code, pdf, office, ebook, photo, music, "" (names only)
    const char *group;    // what Control Panel › Search counts it as: text, pdf, office, code, ebook, photo, music, video, other
    const char *label;    // shown beside a result
    const char *filter;   // kind:WORD finds it (document, pdf, picture, music, video, sheet, slides, text, code, ebook, archive, app)
};

inline const QHash<QString, Kind> &table()
{
    static const QHash<QString, Kind> t{
        {"txt", {"text", "text", "Text", "text"}},           {"log", {"text", "text", "Text", "text"}},
        {"md", {"markdown", "text", "Text", "text"}},         {"markdown", {"markdown", "text", "Text", "text"}},
        {"rst", {"text", "text", "Text", "text"}},            {"org", {"text", "text", "Text", "text"}},
        {"csv", {"text", "office", "Spreadsheet", "sheet"}},  {"tsv", {"text", "office", "Spreadsheet", "sheet"}},
        {"tex", {"text", "text", "Text", "text"}},            {"srt", {"text", "text", "Subtitles", "text"}},
        {"pdf", {"pdf", "pdf", "PDF", "pdf"}},
        {"docx", {"office", "office", "Document", "document"}}, {"docm", {"office", "office", "Document", "document"}},
        {"dotx", {"office", "office", "Document", "document"}}, {"odt", {"office", "office", "Document", "document"}},
        {"xlsx", {"office", "office", "Spreadsheet", "sheet"}}, {"xlsm", {"office", "office", "Spreadsheet", "sheet"}},
        {"ods", {"office", "office", "Spreadsheet", "sheet"}},
        {"pptx", {"office", "office", "Presentation", "slides"}}, {"ppsx", {"office", "office", "Presentation", "slides"}},
        {"odp", {"office", "office", "Presentation", "slides"}},
        {"doc", {"", "office", "Document", "document"}},      {"xls", {"", "office", "Spreadsheet", "sheet"}},
        {"ppt", {"", "office", "Presentation", "slides"}},    {"rtf", {"text", "office", "Document", "document"}},
        {"epub", {"ebook", "ebook", "E-book", "ebook"}},
        {"c", {"code", "code", "Code", "code"}},   {"h", {"code", "code", "Code", "code"}},     {"cpp", {"code", "code", "Code", "code"}},
        {"hpp", {"code", "code", "Code", "code"}}, {"cc", {"code", "code", "Code", "code"}},    {"py", {"code", "code", "Code", "code"}},
        {"js", {"code", "code", "Code", "code"}},  {"ts", {"code", "code", "Code", "code"}},    {"qml", {"code", "code", "Code", "code"}},
        {"rs", {"code", "code", "Code", "code"}},  {"go", {"code", "code", "Code", "code"}},    {"java", {"code", "code", "Code", "code"}},
        {"kt", {"code", "code", "Code", "code"}},  {"swift", {"code", "code", "Code", "code"}}, {"rb", {"code", "code", "Code", "code"}},
        {"php", {"code", "code", "Code", "code"}}, {"sh", {"code", "code", "Code", "code"}},    {"zsh", {"code", "code", "Code", "code"}},
        {"css", {"code", "code", "Code", "code"}}, {"html", {"code", "code", "Web page", "code"}}, {"htm", {"code", "code", "Web page", "code"}},
        {"json", {"code", "code", "Code", "code"}}, {"yaml", {"code", "code", "Code", "code"}}, {"yml", {"code", "code", "Code", "code"}},
        {"toml", {"code", "code", "Code", "code"}}, {"xml", {"code", "code", "Code", "code"}}, {"sql", {"code", "code", "Code", "code"}},
        {"ini", {"code", "code", "Code", "code"}}, {"cmake", {"code", "code", "Code", "code"}}, {"mk", {"code", "code", "Code", "code"}},
        {"jpg", {"photo", "photo", "Photo", "picture"}},  {"jpeg", {"photo", "photo", "Photo", "picture"}},
        {"png", {"photo", "photo", "Picture", "picture"}}, {"webp", {"photo", "photo", "Picture", "picture"}},
        {"heic", {"photo", "photo", "Photo", "picture"}}, {"heif", {"photo", "photo", "Photo", "picture"}},
        {"avif", {"photo", "photo", "Picture", "picture"}}, {"gif", {"photo", "photo", "Picture", "picture"}},
        {"tif", {"photo", "photo", "Picture", "picture"}}, {"tiff", {"photo", "photo", "Picture", "picture"}},
        {"bmp", {"photo", "photo", "Picture", "picture"}}, {"jxl", {"photo", "photo", "Picture", "picture"}},
        {"svg", {"", "photo", "Drawing", "picture"}},
        {"cr2", {"photo", "photo", "Camera raw", "picture"}}, {"nef", {"photo", "photo", "Camera raw", "picture"}},
        {"arw", {"photo", "photo", "Camera raw", "picture"}}, {"dng", {"photo", "photo", "Camera raw", "picture"}},
        {"mp3", {"music", "music", "Song", "music"}},  {"flac", {"music", "music", "Song", "music"}}, {"m4a", {"music", "music", "Song", "music"}},
        {"ogg", {"music", "music", "Song", "music"}},  {"opus", {"music", "music", "Recording", "music"}}, {"wav", {"music", "music", "Sound", "music"}},
        {"aac", {"music", "music", "Song", "music"}},  {"wma", {"music", "music", "Song", "music"}},
        {"mp4", {"", "video", "Video", "video"}}, {"mkv", {"", "video", "Video", "video"}}, {"mov", {"", "video", "Video", "video"}},
        {"webm", {"", "video", "Video", "video"}}, {"avi", {"", "video", "Video", "video"}}, {"m4v", {"", "video", "Video", "video"}},
        {"zip", {"", "other", "Archive", "archive"}}, {"tar", {"", "other", "Archive", "archive"}}, {"gz", {"", "other", "Archive", "archive"}},
        {"xz", {"", "other", "Archive", "archive"}}, {"7z", {"", "other", "Archive", "archive"}},   {"rar", {"", "other", "Archive", "archive"}},
        {"zst", {"", "other", "Archive", "archive"}},
        {"fxboard", {"", "other", "Whiteboard", "document"}}, {"ferrixpasswords", {"", "other", "Passwords export", ""}},
        {"deb", {"", "other", "Package", "app"}}, {"appimage", {"", "other", "App", "app"}}, {"rpm", {"", "other", "Package", "app"}},
        {"flatpakref", {"", "other", "App", "app"}},
    };
    return t;
}

inline Kind of(const QString &name)
{
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot > 0) {
        const auto it = table().constFind(name.mid(dot + 1).toLower());
        if (it != table().constEnd()) return *it;
    }
    return {"", "other", "File", ""};
}

/** Disk images and machines: names only, never opened (Control Panel › Search › Left out) */
inline bool namesOnlyByKind(const QString &name)
{
    static const QStringList ext{".iso", ".img", ".qcow2", ".vmdk", ".vdi", ".vhd", ".vhdx", ".raw"};
    for (const QString &e : ext)
        if (name.endsWith(e, Qt::CaseInsensitive)) return true;
    return false;
}
}
