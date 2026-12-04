#pragma once
// Files' folder model (src/files/folder.h) for the picker: the same items,
// with what the app can't take faded (another kind of file than its filter
// asks for, or any file when it wants a folder), and the small checks Save
// needs (a name that can be a file name, one that is there already).
#include "folder.h"

#include <QQmlEngine>
#include <QRegularExpression>
#include <QVariantMap>

class PickerFolder : public FolderModel
{
    Q_OBJECT
    QML_ELEMENT
    // The app's filter as Picker.qml has it: { name, rules: [{ mime, pattern }] }; {} = everything
    Q_PROPERTY(QVariantMap fileFilter READ fileFilter WRITE setFileFilter NOTIFY fileFilterChanged)
    // Choosing a folder: every file is faded
    Q_PROPERTY(bool foldersOnly READ foldersOnly WRITE setFoldersOnly NOTIFY fileFilterChanged)

  public:
    explicit PickerFolder(QObject *parent = nullptr);
    QVariant data(const QModelIndex &index, int role) const override;

    QVariantMap fileFilter() const { return m_filter; }
    void setFileFilter(const QVariantMap &filter);
    bool foldersOnly() const { return m_foldersOnly; }
    void setFoldersOnly(bool on);

    /** Whether the row can be chosen (folders always can: they open). */
    Q_INVOKABLE bool takesRow(int row) const;
    /** Whether a file of this name and MIME type passes the filter. */
    Q_INVOKABLE bool takes(const QString &name, const QString &mime) const;
    /** The path of a name in this folder. */
    Q_INVOKABLE QString join(const QString &name) const;
    Q_INVOKABLE bool exists(const QString &name) const;
    Q_INVOKABLE bool isDirPath(const QString &path) const;
    /** Why this can't be a file's name here ("" when it can). */
    Q_INVOKABLE QString checkName(const QString &name) const;
    /** "Report (2).pdf" when "Report.pdf" is taken; the name itself when it's free. */
    Q_INVOKABLE QString freeName(const QString &name) const;
    /** Whether new files can be made here. */
    Q_INVOKABLE bool writable() const;
    /** The filter's first pattern as an extension (".png"), for a name typed without one; "" if none. */
    Q_INVOKABLE QString extensionFor(const QVariantMap &filter) const;

  signals:
    void fileFilterChanged();

  private:
    void rebuild();
    QVariantMap m_filter;
    bool m_foldersOnly = false;
    QList<QRegularExpression> m_globs;
    QStringList m_mimes;
};
