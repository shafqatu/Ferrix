// Which words and cells are told apart between two versions.
#include "compare.h"

#include <QElapsedTimer>
#include <QTest>

using namespace versions;

class CompareTests : public QObject
{
    Q_OBJECT
    static QList<Block> doc(std::initializer_list<const char *> paragraphs)
    {
        QList<Block> out;
        for (const char *p : paragraphs) out += {QStringLiteral("p"), 1, QString::fromUtf8(p)};
        return out;
    }

  private slots:
    void wordsGoneAndNew()
    {
        const TextChange c = compareText(doc({"We leave on Friday after work.", "Soup at Sam’s."}), doc({"We leave on Friday at four.", "Soup at Sam’s.", "Bring socks."}));
        QCOMPARE(c.gone, 2);
        QCOMPARE(c.came, 4);
        QCOMPARE(c.then.at(0).html, QStringLiteral("We leave on Friday <span class=\"x\">after work.</span>"));
        QCOMPARE(c.now.at(0).html, QStringLiteral("We leave on Friday <span class=\"x\">at four.</span>"));
        QVERIFY(!c.then.at(1).changed && !c.now.at(1).changed && c.now.at(2).changed);
        QCOMPARE(c.firstThen, 0);
        QCOMPARE(c.firstNow, 0);
    }
    void loneWordsGoWithTheRest()
    {
        const TextChange c = compareText(doc({"The lake, or the coast if it rains."}), doc({"We drive round the north side."}));
        QCOMPARE(c.gone, 8);
        QCOMPARE(c.came, 6);
        QCOMPARE(c.then.at(0).html, QStringLiteral("<span class=\"x\">The lake, or the coast if it rains.</span>"));
    }
    void theSame()
    {
        const TextChange c = compareText(doc({"One.", "Two."}), doc({"One.", "Two."}));
        QVERIFY(c.same());
        QCOMPARE(c.firstThen, -1);
    }
    void allOfItGone()
    {
        const TextChange c = compareText(doc({"One two three", "four"}), {});
        QCOMPARE(c.gone, 4);
        QCOMPARE(c.came, 0);
        QVERIFY(c.now.isEmpty());
    }
    void markupIsOnlyWords()
    {
        const TextChange c = compareText(doc({"<b>a</b> & \"b\""}), doc({"c"}));
        QCOMPARE(c.then.at(0).html, QStringLiteral("<span class=\"x\">&lt;b&gt;a&lt;/b&gt; &amp; &quot;b&quot;</span>"));
    }
    void linesKeepTheirSpaces()
    {
        const TextChange c = compareText(linesOf(QStringLiteral("if x:\n\treturn 1\n")), linesOf(QStringLiteral("if x:\r\n\treturn 2")));
        QCOMPARE(c.then.size(), 2);
        QCOMPARE(c.then.at(1).html, QStringLiteral("\u00a0\u00a0\u00a0\u00a0return <span class=\"x\">1</span>"));
        QCOMPARE(c.gone, 1);
    }
    void writingWithoutSpaces()
    {
        const TextChange c = compareText(doc({"我们星期五出发"}), doc({"我们星期六出发"}));
        QCOMPARE(c.gone, 1);
        QCOMPARE(c.came, 1);
        QCOMPARE(c.then.at(0).html, QStringLiteral("我们星期<span class=\"x\">五</span>出发"));
    }
    void longOnesDontTakeLong()
    {
        QList<Block> a, b;
        for (int i = 0; i < 20000; ++i) {
            a += {QStringLiteral("line"), 1, QStringLiteral("line %1 of a long file with some words in it").arg(i)};
            b += {QStringLiteral("line"), 1, i % 50 == 7 ? QStringLiteral("another line") : a.last().text};
        }
        std::reverse(b.begin() + 5000, b.begin() + 9000);
        QElapsedTimer t;
        t.start();
        const TextChange c = compareText(a, b);
        QVERIFY(!c.same());
        QVERIFY2(t.elapsed() < 4000, qPrintable(QString::number(t.elapsed())));
    }
    void cells()
    {
        const Sheet a{QStringLiteral("2026"), {{"", "Oct", "Nov"}, {"Rent", "820", "820"}, {"Food", "310", "295"}, {"Savings", "150", "150"}}};
        const Sheet b{QStringLiteral("2026"), {{"", "Oct", "Nov"}, {"Rent", "820", "820"}, {"Travel", "64"}, {"Food", "310", "", "9"}, {"Savings", "150", "150"}}};
        const QList<SheetChange> c = compareSheets({a}, {b});
        QCOMPARE(c.size(), 1);
        QCOMPARE(c.at(0).changed, 4);   // Travel and its 64, Food's 295 gone, its 9 new
        QVERIFY(!c.at(0).now.at(1).at(1).changed);
        QVERIFY(c.at(0).now.at(2).at(0).changed && c.at(0).now.at(2).at(1).changed);
        QVERIFY(!c.at(0).now.at(3).at(1).changed && c.at(0).now.at(3).at(2).changed && c.at(0).now.at(3).at(3).changed);
        QVERIFY(c.at(0).then.at(2).at(2).changed);
        QVERIFY(!c.at(0).now.at(4).at(1).changed);
        QCOMPARE(c.at(0).widths, (QList<int>{7, 3, 3, 1}));
        QCOMPARE(c.at(0).firstNow, 2);
    }
    void sheetsByName()
    {
        const QList<SheetChange> c = compareSheets({{QStringLiteral("A"), {{"1"}}}, {QStringLiteral("B"), {{"2"}}}}, {{QStringLiteral("B"), {{"2"}}}, {QStringLiteral("C"), {{"3"}}}});
        QCOMPARE(c.size(), 3);
        QCOMPARE(c.at(0).changed, 0);
        QCOMPARE(c.at(1).changed, 1);
        QCOMPARE(c.at(2).name, QStringLiteral("A"));
        QCOMPARE(c.at(2).changed, 1);
    }
    void commaSeparated()
    {
        const Sheet s = sheetOf(QStringLiteral("a,\"b, \"\"c\"\"\"\r\n1,2\n"), u',');
        QCOMPARE(s.rows, (QList<QStringList>{{"a", "b, \"c\""}, {"1", "2"}}));
    }
};

int runCompareTests(int argc, char **argv)
{
    CompareTests t;
    return QTest::qExec(&t, argc, argv);
}
#include "compare.moc"
