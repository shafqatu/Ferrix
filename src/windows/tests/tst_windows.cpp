// Tests of ferrix-windows' text rules: the registry files it changes and
// Windows' command lines (make tests APP=windows).
#include "regfile.h"
#include "winrules.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ferrixwindows;

class TestWindows : public QObject
{
    Q_OBJECT

private slots:
    void regFileChangesAndAdds()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("user.reg");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("WINE REGISTRY Version 2\n;; All keys relative to \\\\User\\\\S-1-5-21-0-0-0-1000\n\n#arch=win64\n\n"
                "[Software\\\\Wine\\\\Drivers] 1733900000\n#time=1db4b7e0e2c3f00\n\"Graphics\"=\"x11\"\n\n"
                "[Control Panel\\\\Desktop] 1733900000\n\"LogPixels\"=dword:00000060\n");
        f.close();

        RegFile reg;
        QVERIFY(reg.load(path));
        reg.set("software\\wine\\drivers", "graphics", RegFile::str("wayland"));        // any case
        reg.set("Software\\Wine\\WineBrowser", "Browsers", RegFile::str("/usr/libexec/ferrix-windows-link"));
        reg.set("Control Panel\\Desktop", "LogPixels", RegFile::dword(144));
        reg.set("Software\\Wine\\Fonts\\Replacements", "Arial", RegFile::str("Liberation \"Sans\""));
        reg.remove("Software\\Wine\\Drivers", "Audio");   // not there: nothing happens
        QVERIFY(reg.save());

        QFile g(path);
        QVERIFY(g.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(g.readAll());
        QVERIFY(text.contains("\"graphics\"=\"wayland\""));
        QVERIFY(!text.contains("\"Graphics\"=\"x11\""));
        QCOMPARE(text.count("[Software\\\\Wine\\\\Drivers]"), 1);
        QVERIFY(text.contains("[Software\\\\Wine\\\\WineBrowser]"));
        QVERIFY(text.contains("\"LogPixels\"=dword:00000090"));
        QVERIFY(text.contains("\"Arial\"=\"Liberation \\\"Sans\\\"\""));
        // The value lands after the section's #time line, inside the section
        const int head = text.indexOf("[Software\\\\Wine\\\\Drivers]");
        QVERIFY(text.indexOf("#time=", head) < text.indexOf("\"graphics\"", head));
        QVERIFY(text.indexOf("\"graphics\"", head) < text.indexOf("[Control Panel"));

        RegFile again;
        QVERIFY(again.load(path));
        QCOMPARE(again.value("Software\\Wine\\Drivers", "Graphics"), QString("\"wayland\""));
        QCOMPARE(again.value("Software\\Wine\\Nothing", "X"), QString());
    }

    void commandLines_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QStringList>("args");
        QTest::newRow("plain") << "-multiInst -nosession" << QStringList{"-multiInst", "-nosession"};
        QTest::newRow("quoted") << "\"C:\\Program Files\\X\\a b.txt\" /s" << QStringList{"C:\\Program Files\\X\\a b.txt", "/s"};
        QTest::newRow("empty quotes") << "a \"\" b" << QStringList{"a", "", "b"};
        QTest::newRow("escaped quote") << "say \\\"hi\\\"" << QStringList{"say", "\"hi\""};
        QTest::newRow("backslashes") << "C:\\dir\\ next" << QStringList{"C:\\dir\\", "next"};
        QTest::newRow("nothing") << "   " << QStringList{};
    }

    void commandLines()
    {
        QFETCH(QString, line);
        QFETCH(QStringList, args);
        QCOMPARE(splitArgs(line), args);
    }

    void openCommands()
    {
        QCOMPARE(commandProgram("\"C:\\Program Files\\Notepad++\\notepad++.exe\" \"%1\""), QString("C:\\Program Files\\Notepad++\\notepad++.exe"));
        QCOMPARE(commandProgram("C:\\Tools\\viewer.EXE %1"), QString("C:\\Tools\\viewer.EXE"));
        QCOMPARE(regUnescape("C:\\\\Program Files\\\\X \\\"q\\\""), QString("C:\\Program Files\\X \"q\""));
    }
};

QTEST_GUILESS_MAIN(TestWindows)
#include "tst_windows.moc"
