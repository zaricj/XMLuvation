// Characterisation tests: the C++ export must reproduce the Python/legacy CSV output byte
// for byte (port of tests/integration/test_export.py; golden files in tests/golden).

#include "application/ExportXPathCsv.h"
#include "domain/Errors.h"
#include "infrastructure/XmlEngine.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <atomic>
#include <mutex>

using namespace xmluvation;
using namespace Qt::StringLiterals;

namespace {

const QString kTests = QStringLiteral(XMLUVATION_PY_TESTS_DIR);

QByteArray readAll(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QByteArray("<missing ") + path.toUtf8() + '>';
    return file.readAll();
}

void writeText(const QString &path, const QByteArray &text)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
}

QStringList toList(const QJsonValue &value)
{
    QStringList out;
    for (const QJsonValue &v : value.toArray())
        out.append(v.toString());
    return out;
}

ExportSpec spec(const QString &folder, const QString &out, const QStringList &xpaths,
                const QStringList &headers, bool group, CsvOptions csv = {})
{
    return makeSpec(folder, xpaths, headers.join(QStringLiteral(", ")), out, group, 4, csv);
}

QString titleOf(const std::function<void()> &fn)
{
    try {
        fn();
    } catch (const AppError &e) {
        return e.title();
    }
    return QStringLiteral("<no error>");
}

class CancelAfterFirst final : public ProgressReporter {
public:
    explicit CancelAfterFirst(const CancellationToken &token) : m_token(token) {}
    void progress(qint64, qint64, const QString &) override { m_token.cancel(); }
    void message(const QString &) override {}

private:
    CancellationToken m_token;
};

} // namespace

class TestExport : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() { initXmlLibrary(); }

    void matchesLegacyGolden_data()
    {
        QTest::addColumn<QString>("caseName");
        QTest::addColumn<bool>("group");
        for (const char *name : {"all_filters", "anchored_units", "profile_overview", "element_counts", "conf_usage"})
            for (bool group : {false, true})
                QTest::addRow("%s/group_%s", name, group ? "true" : "false") << QString::fromLatin1(name) << group;
    }
    void matchesLegacyGolden()
    {
        QFETCH(QString, caseName);
        QFETCH(bool, group);
        const QJsonObject cases =
            QJsonDocument::fromJson(readAll(kTests + u"/golden/cases.json"_s)).object().value(u"export"_s).toObject();
        const QJsonObject c = cases.value(caseName).toObject();
        QTemporaryDir dir;
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        const ExportResult result = runExport(
            spec(kTests + u"/fixtures/profiles"_s, out, toList(c.value(u"xpaths"_s)), toList(c.value(u"headers"_s)), group),
            reporter, CancellationToken());
        const QString golden =
            kTests + QStringLiteral("/golden/%1__group_%2.csv").arg(caseName, group ? u"true"_s : u"false"_s);
        QCOMPARE(readAll(out), readAll(golden));
        QCOMPARE(result.totalFiles, qint64(4));
        QCOMPARE(result.processedFiles, qint64(4));
        QVERIFY(!result.cancelled);
    }

    void rowOrderIsDeterministic()
    {
        const QJsonObject c = QJsonDocument::fromJson(readAll(kTests + u"/golden/cases.json"_s))
                                  .object()
                                  .value(u"export"_s)
                                  .toObject()
                                  .value(u"all_filters"_s)
                                  .toObject();
        QTemporaryDir dir;
        QList<QByteArray> outputs;
        for (int i = 0; i < 3; ++i) {
            const QString out = dir.filePath(QStringLiteral("o%1.csv").arg(i));
            NullReporter reporter;
            runExport(spec(kTests + u"/fixtures/profiles"_s, out, toList(c.value(u"xpaths"_s)),
                           toList(c.value(u"headers"_s)), false),
                      reporter, CancellationToken());
            outputs.append(readAll(out));
        }
        QCOMPARE(outputs[0], outputs[1]);
        QCOMPARE(outputs[1], outputs[2]);
    }

    void unparsableFileIsReportedNotSilent()
    {
        QTemporaryDir dir;
        writeText(dir.filePath(u"good.xml"_s), "<r><a id='1'/></r>");
        writeText(dir.filePath(u"empty.xml"_s), "");
        NullReporter reporter;
        const ExportResult result =
            runExport(spec(dir.path(), dir.filePath(u"out.csv"_s), {u"//a/@id"_s}, {u"ID"_s}, false), reporter,
                      CancellationToken());
        QCOMPARE(result.errors.size(), 1);
        QCOMPARE(result.errors[0].fileName, u"empty.xml"_s);
        QCOMPARE(result.rowsWritten, qint64(1));
        QVERIFY(summaryText(result).contains(u"Errors encountered: 1"_s));
    }

    void countFunctionIsSupported()
    {
        QTemporaryDir dir;
        writeText(dir.filePath(u"a.xml"_s), "<r><a/><a/><a/></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        const ExportResult result =
            runExport(spec(dir.path(), out, {u"count(//a)"_s}, {u"As"_s}, false), reporter, CancellationToken());
        QCOMPARE(readAll(out), QByteArray("Filename,As Match Count\r\na,3\r\n"));
        QVERIFY(result.errors.isEmpty());
    }

    void lockedOutputRaisesInsteadOfHanging()
    {
        QTemporaryDir dir;
        const QString out = dir.filePath(u"locked.csv"_s);
        writeText(out, "");
        QFile::setPermissions(out, QFileDevice::ReadOwner);
        NullReporter reporter;
        const QString title = titleOf([&] {
            runExport(spec(kTests + u"/fixtures/profiles"_s, out, {u"//field/@name"_s}, {u"F"_s}, false), reporter,
                      CancellationToken());
        });
        QFile::setPermissions(out, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QCOMPARE(title, u"Cannot write output file"_s);
    }

    void cancelStopsEarlyAndKeepsRowsWritten()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 200; ++i)
            writeText(dir.filePath(QStringLiteral("f%1.xml").arg(i, 3, 10, QLatin1Char('0'))),
                      QStringLiteral("<r><a id='%1'/></r>").arg(i).toUtf8());
        CancellationToken token;
        CancelAfterFirst reporter(token);
        const QString out = dir.filePath(u"out.csv"_s);
        const ExportResult result =
            runExport(spec(dir.path(), out, {u"//a/@id"_s}, {u"ID"_s}, false), reporter, token);
        QVERIFY(result.cancelled);
        QVERIFY(result.processedFiles < 200);
        QVERIFY(summaryText(result).contains(u"aborted"_s));
        // Partial result: header plus exactly the rows of the processed files, in order.
        const QList<QByteArray> lines = readAll(out).split('\n');
        QCOMPARE(lines.first(), QByteArray("Filename,ID\r"));
        QCOMPARE(qsizetype(result.rowsWritten), lines.size() - 2); // header + trailing ""
        QCOMPARE(lines[1], QByteArray("f000,0\r"));
    }

    void validation_data()
    {
        QTest::addColumn<QStringList>("xpaths");
        QTest::addColumn<QString>("headers");
        QTest::addColumn<QString>("output");
        QTest::addColumn<QString>("title");
        QTest::newRow("no output") << QStringList{u"//a/@id"_s} << u"ID"_s << QString() << u"Invalid CSV Output"_s;
        QTest::newRow("not csv") << QStringList{u"//a/@id"_s} << u"ID"_s << u"out.txt"_s
                                 << u"CSV Output Path is Invalid"_s;
        QTest::newRow("no xpaths") << QStringList{} << QString() << u"out.csv"_s << u"No XPath Expressions"_s;
        QTest::newRow("mismatch") << QStringList{u"//a/@id"_s, u"//b/@id"_s} << u"ID"_s << u"out.csv"_s
                                  << u"Header/XPath Length Mismatch"_s;
        QTest::newRow("duplicate") << QStringList{u"//a/@id"_s, u"//b/@id"_s} << u"ID, ID"_s << u"out.csv"_s
                                   << u"Duplicate CSV Headers"_s;
    }
    void validation()
    {
        QFETCH(QStringList, xpaths);
        QFETCH(QString, headers);
        QFETCH(QString, output);
        QFETCH(QString, title);
        QTemporaryDir dir;
        const QString out = output.isEmpty() ? QString() : dir.filePath(output);
        QCOMPARE(titleOf([&] { makeSpec(dir.path(), xpaths, headers, out, false); }), title);
    }

    void validationRejectsMissingFolder()
    {
        QTemporaryDir dir;
        QCOMPARE(titleOf([&] { makeSpec(dir.filePath(u"missing"_s), {u"//a"_s}, u"A"_s, dir.filePath(u"o.csv"_s), false); }),
                 u"Invalid XML Folder"_s);
    }

    void validationRejectsInvalidXPath()
    {
        QTemporaryDir dir;
        QCOMPARE(titleOf([&] { makeSpec(dir.path(), {u"//a[@"_s}, u"A"_s, dir.filePath(u"o.csv"_s), false); }),
                 u"XPathSyntaxError"_s);
    }

    void inflightByteBudgetLimitsConcurrency()
    {
        QTemporaryDir dir;
        for (int n = 0; n < 6; ++n)
            writeText(dir.filePath(QStringLiteral("f%1.xml").arg(n)), QStringLiteral("<r><a id=\"%1\"/></r>").arg(n).toUtf8());
        std::atomic<int> active{0};
        std::atomic<int> peak{0};
        ExportTuning tuning;
        tuning.inflightBytesBudget = 1; // one file at a time
        tuning.jobObserver = [&](bool started) {
            if (started) {
                const int now = ++active;
                int seen = peak.load();
                while (now > seen && !peak.compare_exchange_weak(seen, now)) {
                }
            } else {
                --active;
            }
        };
        const QString out = dir.filePath(u"o.csv"_s);
        NullReporter reporter;
        const ExportResult result =
            runExport(spec(dir.path(), out, {u"//a/@id"_s}, {u"ID"_s}, false), reporter, CancellationToken(), tuning);
        QCOMPARE(peak.load(), 1);
        QCOMPARE(result.rowsWritten, qint64(6));
        QCOMPARE(readAll(out), QByteArray("Filename,ID\r\nf0,0\r\nf1,1\r\nf2,2\r\nf3,3\r\nf4,4\r\nf5,5\r\n"));
    }

    // ---- new in the C++ port: delimiter and BOM options

    void semicolonDelimiterAndBom()
    {
        QTemporaryDir dir;
        writeText(dir.filePath(u"a.xml"_s), "<r><a id='1;2' d='x, y'/><a id='3' d='Prüfung'/></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        runExport(spec(dir.path(), out, {u"//a/@id"_s, u"//a/@d"_s}, {u"ID"_s, u"D"_s}, false, CsvOptions{u';', true}),
                  reporter, CancellationToken());
        QCOMPARE(readAll(out), QByteArray("\xEF\xBB\xBF" "Filename;ID;D\r\na;\"1;2\";x, y\r\na;3;Pr\xC3\xBC" "fung\r\n"));
    }

    // ---- value formatting edge cases (format_match_value)

    void textNodesAreStrippedAndJoined()
    {
        // Python strip(), line breaks -> spaces, whitespace-only values dropped when
        // grouping, CDATA merged into the surrounding text (lxml strip_cdata=True).
        QTemporaryDir dir;
        writeText(dir.filePath(u"a.xml"_s),
                  "<r><e>  hello\n world </e><e><c/>tail</e><e>   </e><e><![CDATA[cd]]>ata</e></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        runExport(spec(dir.path(), out, {u"//e/text()"_s}, {u"T"_s}, true), reporter, CancellationToken());
        QCOMPARE(readAll(out), QByteArray("Filename,T\r\na,hello  world; tail; cdata\r\n"));
    }

    void anchorKeepsCellsOfOneElementOnOneRow()
    {
        QTemporaryDir dir;
        writeText(dir.filePath(u"a.xml"_s),
                  "<r><u name='U1'><d>one</d></u><u name='U2'/><u name='U3'><d>three</d></u></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        runExport(spec(dir.path(), out, {u"/r/u/@name"_s, u"/r/u/d/text()"_s}, {u"N"_s, u"D"_s}, false), reporter,
                  CancellationToken());
        QCOMPARE(readAll(out), QByteArray("Filename,N,D\r\na,U1,one\r\na,U2,\r\na,U3,three\r\n"));
    }

    void externalEntitiesAreNotLoaded()
    {
        QTemporaryDir dir;
        writeText(dir.filePath(u"secret.txt"_s), "TOPSECRET");
        writeText(dir.filePath(u"a.xml"_s),
                  "<!DOCTYPE r [<!ENTITY int 'inner'><!ENTITY ext SYSTEM 'secret.txt'>]>"
                  "<r><a>&int;</a><b>&ext;</b></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        runExport(spec(dir.path(), out, {u"//a/text()"_s, u"//b/text()"_s}, {u"A"_s, u"B"_s}, true), reporter,
                  CancellationToken());
        const QByteArray csv = readAll(out);
        QVERIFY2(csv.contains("inner"), csv.constData());
        QVERIFY2(!csv.contains("TOPSECRET"), csv.constData());
    }

    void nonAsciiFileNamesAndFolders()
    {
        QTemporaryDir dir;
        const QString folder = dir.filePath(u"Prüfung ß"_s);
        QVERIFY(QDir().mkpath(folder));
        writeText(folder + u"/Straße.xml"_s, "<r><a id='1'/></r>");
        writeText(folder + u"/strasse2.XML"_s, "<r><a id='2'/></r>");
        writeText(folder + u"/ignored.xml.bak"_s, "<r><a id='3'/></r>");
        const QString out = dir.filePath(u"out.csv"_s);
        NullReporter reporter;
        const ExportResult result =
            runExport(spec(folder, out, {u"//a/@id"_s}, {u"ID"_s}, false), reporter, CancellationToken());
        QCOMPARE(result.totalFiles, qint64(2));
        // casefold: "straße" -> "strasse" sorts before "strasse2".
        QCOMPARE(readAll(out), QByteArray("Filename,ID\r\nStra\xC3\x9F" "e,1\r\nstrasse2,2\r\n"));
    }
};

QTEST_GUILESS_MAIN(TestExport)
#include "tst_export.moc"
