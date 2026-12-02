#pragma once
// One open PDF: its pages, text, links, outline, annotations and form fields
// for QML, with undo, saving and the changes PDFMason makes to it. Poppler
// reads, draws and edits it; qpdf (pdfops) reshapes it. Coordinates given to
// and from QML are fractions of the page (0–1, from the top left), so they
// fit any zoom.
#include <QHash>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <memory>

struct DocCore;
namespace Poppler { class Annotation; class Page; class Document; }

class PdfDocument : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int docId READ docId CONSTANT)
    Q_PROPERTY(QString path READ path NOTIFY pathChanged)
    Q_PROPERTY(QString name READ name NOTIFY pathChanged)
    Q_PROPERTY(bool untitled READ untitled NOTIFY pathChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)          // "", "ok", "password", "error"
    Q_PROPERTY(QString error READ error NOTIFY statusChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY layoutChanged)
    Q_PROPERTY(int layoutRevision READ layoutRevision NOTIFY layoutChanged)
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY undoChanged)
    Q_PROPERTY(QString redoLabel READ redoLabel NOTIFY undoChanged)
    Q_PROPERTY(QVariantList outline READ outline NOTIFY layoutChanged)
    Q_PROPERTY(bool hasForms READ hasForms NOTIFY layoutChanged)
    Q_PROPERTY(bool encrypted READ encrypted NOTIFY layoutChanged)
    Q_PROPERTY(bool signedDigitally READ signedDigitally NOTIFY layoutChanged)
    Q_PROPERTY(int redactionCount READ redactionCount NOTIFY revisionChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)

  public:
    explicit PdfDocument(QObject *parent = nullptr);
    ~PdfDocument() override;

    /** The name new annotations carry as their author. */
    static void setAuthorName(const QString &name);

    int docId() const { return m_id; }
    QString path() const { return m_path; }
    QString name() const;
    bool untitled() const { return m_untitled; }
    QString status() const { return m_status; }
    QString error() const { return m_error; }
    int pageCount() const { return int(m_sizes.size()); }
    int layoutRevision() const { return m_layoutRev; }
    int revision() const { return m_revision; }
    bool modified() const;
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    QString undoLabel() const;
    QString redoLabel() const;
    QVariantList outline() const { return m_outline; }
    bool hasForms() const { return m_hasForms; }
    bool encrypted() const { return m_encrypted; }
    bool signedDigitally() const { return m_signed; }
    int redactionCount();
    bool searching() const { return m_searching; }

    // ---- opening ----------------------------------------------------------
    /** Open a PDF, or a picture (as a new one-page PDF). */
    Q_INVOKABLE bool load(const QString &path);
    Q_INVOKABLE bool unlock(const QString &password);
    /** A new document from other PDFs, pictures and open documents (PdfDocument objects). */
    Q_INVOKABLE bool loadCombination(const QVariantList &sources, const QString &suggestedPath);
    /** A new, unsaved document from pictures. */
    Q_INVOKABLE bool loadImages(const QStringList &paths, const QString &suggestedPath);

    // ---- pages --------------------------------------------------------------
    Q_INVOKABLE QSizeF pageSize(int page) const;                 // in points
    Q_INVOKABLE QVariantList pageSizes() const;                  // [{ w, h }] in points
    Q_INVOKABLE int pageRevision(int page) const;
    Q_INVOKABLE QString pageLabel(int page) const;

    // ---- text -----------------------------------------------------------------
    Q_INVOKABLE int wordCount(int page);
    /** The word nearest a point, for selecting: the closest on the closest line. */
    Q_INVOKABLE int nearestWord(int page, qreal x, qreal y);
    /** The word under a point, or -1. */
    Q_INVOKABLE int wordAt(int page, qreal x, qreal y);
    /** Rectangles, one per line, covering words from..to (inclusive; -1 = page end). */
    Q_INVOKABLE QVariantList selectionRects(int page, int from, int to);
    Q_INVOKABLE QString selectionText(int startPage, int startWord, int endPage, int endWord);
    Q_INVOKABLE QString pageText(int page);
    Q_INVOKABLE QVariantList links(int page);
    /** Look for text in every page, in the background: results arrive through found(). */
    Q_INVOKABLE int find(const QString &text, bool matchCase, bool wholeWords);
    Q_INVOKABLE void stopFind();

    // ---- annotations ------------------------------------------------------------
    Q_INVOKABLE QVariantList annotations(int page);
    /** Everything worth listing as a comment, in page order. */
    Q_INVOKABLE QVariantList comments();
    /** Add one: { type, x, y, w, h, color, width, opacity, paths, points, quads, contents, fontSize }. Returns its id. */
    Q_INVOKABLE QString addAnnotation(int page, const QVariantMap &spec);
    /** Text markup over selected words (highlight, underline, strike, squiggly). */
    Q_INVOKABLE QString markText(int startPage, int startWord, int endPage, int endWord, const QString &type,
                                 const QString &color);
    /** A picture (a signature) as a stamp; width in page fractions, height follows the picture. */
    Q_INVOKABLE QString addStamp(int page, const QString &imagePath, qreal x, qreal y, qreal w);
    /** Move or resize: the annotation's new bounding box. */
    Q_INVOKABLE void setAnnotationRect(const QString &id, qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE void setAnnotationColor(const QString &id, const QString &color);
    Q_INVOKABLE void setAnnotationWidth(const QString &id, qreal width);
    Q_INVOKABLE void setAnnotationContents(const QString &id, const QString &text);
    Q_INVOKABLE void removeAnnotation(const QString &id);
    Q_INVOKABLE QVariantMap annotation(const QString &id);

    // ---- forms ----------------------------------------------------------------------
    Q_INVOKABLE QVariantList formFields(int page);
    Q_INVOKABLE void setFieldText(int page, int fieldId, const QString &text);
    Q_INVOKABLE void setFieldChecked(int page, int fieldId, bool checked);
    Q_INVOKABLE void setFieldChoice(int page, int fieldId, int choice);

    // ---- undo ----------------------------------------------------------------------------
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();

    // ---- pages: reshaping (results: { ok, error }) --------------------------------------------
    Q_INVOKABLE QVariantMap rotatePages(const QVariantList &pages, int degrees);
    Q_INVOKABLE QVariantMap deletePages(const QVariantList &pages);
    Q_INVOKABLE QVariantMap duplicatePages(const QVariantList &pages);
    /** Move pages so they come before page `before` (pageCount = to the end). */
    Q_INVOKABLE QVariantMap movePages(const QVariantList &pages, int before);
    /** Insert another PDF's pages, or pictures, before page `at`. */
    Q_INVOKABLE QVariantMap insertFiles(const QStringList &paths, int at);
    Q_INVOKABLE QVariantMap extractPages(const QVariantList &pages, const QString &path);

    // ---- saving -------------------------------------------------------------------------------
    Q_INVOKABLE QVariantMap save(const QString &path = QString());
    /** Burn redactions in: each page with a box becomes a picture of itself. */
    Q_INVOKABLE QVariantMap applyRedactions();
    /** Finalize for sharing: a separate, cleaned-up copy. options: redact, flatten, strip, summary, password. */
    Q_INVOKABLE QVariantMap saveShareable(const QString &path, const QVariantMap &options);

    /** For tests: what a PDF file holds, as text. */
    static QString describeFile(const QString &path);

  signals:
    void pathChanged();
    void statusChanged();
    void layoutChanged();
    void revisionChanged();
    void modifiedChanged();
    void undoChanged();
    void searchingChanged();
    /** Matches from find(): [{ page, x, y, w, h }], more may follow until done. */
    void found(int token, const QVariantList &matches, bool done);
    /** An annotation or field changed on a page (to redraw it). */
    void pageChanged(int page);

  private:
    struct Word
    {
        QString text;
        QRectF rect;      // fractions of the page
        bool spaceAfter = false;
        int line = 0;
    };
    struct Op
    {
        enum Kind { Add, Remove, Change, Field, Snapshot } kind = Add;
        QString label;
        int page = -1;
        QString id;
        int fieldId = -1;
        QVariantMap before, after;
        QByteArray bytesBefore, bytesAfter;
        QImage image;
    };

    void setStatus(const QString &status, const QString &error = QString());
    bool adopt(std::unique_ptr<Poppler::Document> doc);
    void afterOpen();
    bool loadBytes(const QByteArray &bytes, const QString &suggestedPath, bool untitled);
    bool reloadBytes(const QByteArray &bytes);
    QByteArray currentBytes();
    void readLayout();
    void ensureNames();
    const QVector<Word> &words(int page);
    void touchPage(int page);
    void touchAll();

    std::unique_ptr<Poppler::Annotation> findAnnot(Poppler::Page *page, const QString &id) const;
    int pageOfAnnotation(const QString &id);
    QVariantMap specOf(Poppler::Annotation *a, int page);
    std::unique_ptr<Poppler::Annotation> create(int page, const QVariantMap &spec, const QImage &stamp);
    void applySpec(Poppler::Annotation *a, int page, const QVariantMap &spec);
    QString addFromSpec(int page, QVariantMap spec, const QImage &stamp, const QString &label);
    bool recreatable(const QVariantMap &spec) const;

    void push(Op op);
    void apply(const Op &op, bool forward);
    QVariantMap reshape(const QString &label, const std::function<QByteArray(const QByteArray &, QString *)> &change);
    QVariantMap setFieldValue(int page, int fieldId, const QVariant &value, bool record);
    QByteArray redactedBytes(QString *error);
    void generatePendingAppearances();

    std::shared_ptr<DocCore> m_core;
    int m_id = 0;
    QString m_path;
    bool m_untitled = false;
    QByteArray m_password;
    QString m_status;
    QString m_error;
    QVector<QSizeF> m_sizes;
    QVector<int> m_pageRev;
    int m_revision = 0;
    int m_layoutRev = 0;
    QVariantList m_outline;
    bool m_hasForms = false;
    bool m_encrypted = false;
    bool m_signed = false;
    QHash<int, QVector<Word>> m_words;
    QHash<int, QVariantList> m_annots;
    QSet<int> m_pendingAppearances;
    QList<Op> m_undo, m_redo;
    int m_cleanDepth = 0;
    bool m_dirtyNew = false;            // a new document nobody saved yet
    QHash<QString, QImage> m_stampImages;
    std::shared_ptr<std::atomic<int>> m_findToken;
    bool m_searching = false;
};
