// Ports of tests/unit/test_rows.py, test_xpath_text.py, test_xpath_build.py and the
// Python-semantics helpers the CSV output depends on.

#include "domain/PyText.h"
#include "domain/Rows.h"
#include "domain/XPathBuild.h"
#include "domain/XPathText.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QtTest>

using namespace xmluvation;
using namespace Qt::StringLiterals;

class TestDomain : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // ---- rows
    void ungroupedPadsShorterColumns()
    {
        const QList<ColumnValues> cols{{u"A"_s, true, {u"1"_s, u"2"_s}, 2}, {u"B"_s, true, {u"x"_s}, 1}};
        const QStringList names = csvColumns({u"A"_s, u"B"_s}, {true, true});
        const BuiltRows built = buildRows(u"f"_s, cols, false, names);
        QCOMPARE(built.totalMatches, qint64(3));
        QCOMPARE(built.rows.size(), 2);
        QCOMPARE(built.rows[0], (QStringList{u"f"_s, u"1"_s, u"x"_s}));
        QCOMPARE(built.rows[1], (QStringList{u"f"_s, u"2"_s, QString()}));
    }
    void groupedJoinsNonEmptyValues()
    {
        const QList<ColumnValues> cols{{u"A"_s, true, {u"1"_s, QString(), u"3"_s}, 3}};
        const BuiltRows built = buildRows(u"f"_s, cols, true, csvColumns({u"A"_s}, {true}));
        QCOMPARE(built.rows, (QList<Row>{{u"f"_s, u"1; 3"_s}}));
    }
    void countColumnOnlyOnFirstRow()
    {
        const QList<ColumnValues> cols{{u"E"_s, false, {}, 4}, {u"A"_s, true, {u"a"_s, u"b"_s}, 2}};
        const QStringList names = csvColumns({u"E"_s, u"A"_s}, {false, true});
        QCOMPARE(names, (QStringList{u"Filename"_s, u"E Match Count"_s, u"A"_s}));
        const BuiltRows built = buildRows(u"f"_s, cols, false, names);
        QCOMPARE(built.totalMatches, qint64(6));
        QCOMPARE(built.rows[0][1], u"4"_s);
        QCOMPARE(built.rows[1][1], QString());
    }
    void noMatchesNoRows()
    {
        const BuiltRows built = buildRows(u"f"_s, {{u"A"_s, true, {}, 0}}, false, csvColumns({u"A"_s}, {true}));
        QVERIFY(built.rows.isEmpty());
        QCOMPARE(built.totalMatches, qint64(0));
    }
    void rowsWithoutContentSkippedWhenUngrouped()
    {
        const BuiltRows built =
            buildRows(u"f"_s, {{u"A"_s, true, {QString(), u"x"_s}, 1}}, false, csvColumns({u"A"_s}, {true}));
        QCOMPARE(built.rows, (QList<Row>{{u"f"_s, u"x"_s}}));
    }
    void sameColumnNameLaterWins()
    {
        // Header "X Match Count" (value) and header "X" (count) map to one column; like
        // the Python dict rows the later column's value wins and nothing shifts.
        const QStringList names = csvColumns({u"X Match Count"_s, u"X"_s}, {true, false});
        QCOMPARE(names, (QStringList{u"Filename"_s, u"X Match Count"_s}));
        const BuiltRows built = buildRows(u"f"_s, {{u"X Match Count"_s, true, {u"v"_s}, 1}, {u"X"_s, false, {}, 7}},
                                          false, names);
        QCOMPARE(built.rows, (QList<Row>{{u"f"_s, u"7"_s}}));
    }

    // ---- xpath text
    void smartSplitIgnoresNestedCommas()
    {
        QCOMPARE(smartSplit(u"//a[@x='1,2']/@y, concat(//b, ',' ), //c"_s),
                 (QStringList{u"//a[@x='1,2']/@y"_s, u"concat(//b, ',' )"_s, u"//c"_s}));
        QCOMPARE(smartSplit(u" , ,"_s), QStringList{});
    }
    void isValueXPath()
    {
        QVERIFY(xmluvation::isValueXPath(u"//a/text()"_s));
        QVERIFY(xmluvation::isValueXPath(u"//a/@id  "_s));
        QVERIFY(xmluvation::isValueXPath(u"//a/@xml:lang"_s));
        QVERIFY(!xmluvation::isValueXPath(u"//a"_s));
        QVERIFY(!xmluvation::isValueXPath(u"count(//a)"_s));
    }
    void rowAnchorCasesFromGoldenJson()
    {
        QFile file(QStringLiteral(XMLUVATION_PY_TESTS_DIR "/golden/anchor.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject expected = QJsonDocument::fromJson(file.readAll()).object();
        QFile casesFile(QStringLiteral(XMLUVATION_PY_TESTS_DIR "/golden/cases.json"));
        QVERIFY(casesFile.open(QIODevice::ReadOnly));
        const QJsonObject cases = QJsonDocument::fromJson(casesFile.readAll()).object().value(u"anchor"_s).toObject();
        QVERIFY(!cases.isEmpty());
        for (auto it = cases.begin(); it != cases.end(); ++it) {
            QStringList xpaths;
            for (const QJsonValue &v : it.value().toArray())
                xpaths.append(v.toString());
            const auto anchor = findRowAnchor(xpaths);
            const QJsonValue want = expected.value(it.key());
            if (want.isNull() || want.isUndefined()) {
                QVERIFY2(!anchor, qPrintable(it.key()));
                continue;
            }
            QVERIFY2(anchor.has_value(), qPrintable(it.key()));
            const QJsonArray w = want.toArray(); // [anchor, {xpath: relative}]
            QCOMPARE(anchor->anchor, w.at(0).toString());
            const QJsonObject rel = w.at(1).toObject();
            QCOMPARE(anchor->relative.size(), rel.size());
            for (auto r = rel.begin(); r != rel.end(); ++r)
                QCOMPARE(anchor->relative.value(r.key()), r.value().toString());
        }
    }
    void headersParseAndDuplicates()
    {
        QCOMPARE(parseHeaders(u" A , ,B, C "_s), (QStringList{u"A"_s, u"B"_s, u"C"_s}));
        QCOMPARE(duplicateHeaders({u"A"_s, u"B"_s, u"A"_s, u"A"_s, u"B"_s}), (QStringList{u"A"_s, u"B"_s}));
    }
    void generateHeaderFromXPathAndCriteria()
    {
        QCOMPARE(generateHeader(u"//field/filter/@id"_s, std::nullopt, {}), u"filter @id"_s);
        QCOMPARE(generateHeader(u"//field/filter/@id"_s, std::nullopt, {u"filter @id"_s}), u"filter @id (2)"_s);
        BuildCriteria c{u"filter"_s, {}, u"id"_s, {}, Operator::Equals};
        QCOMPARE(generateHeader(u"//filter[@id]/@id"_s, c, {}), u"filter @id"_s);
        QCOMPARE(generateHeader(u"a"_s, std::nullopt, {}), u"Header"_s);
    }

    // ---- xpath build
    void xpathLiteralQuoting()
    {
        QCOMPARE(xpathLiteral(u"abc"_s), u"'abc'"_s);
        QCOMPARE(xpathLiteral(u"it's"_s), u"\"it's\""_s);
        QCOMPARE(xpathLiteral(u"a'b\"c"_s), u"concat('a', \"'\", 'b\"c')"_s);
    }
    void buildXPathShapes()
    {
        QCOMPARE(buildXPath({u"tag"_s}), u"//tag/text()"_s);
        QCOMPARE(buildXPath({u"tag"_s, {}, u"id"_s}), u"//tag[@id]/@id"_s);
        QCOMPARE(buildXPath({u"tag"_s, u"v"_s}), u"//tag[text()='v']"_s);
        QCOMPARE(buildXPath({u"tag"_s, {}, u"id"_s, u"5"_s, Operator::Greater}), u"//tag[@id > 5]"_s);
        QCOMPARE(buildXPath({u"tag"_s, {}, u"id"_s, u"x"_s, Operator::Smaller}), u"//tag[@id < 'x']"_s);
        QCOMPARE(buildXPath({u"tag"_s, u"v"_s, u"id"_s, u"w"_s, Operator::Contains}),
                 u"//tag[contains(text(), 'v') and contains(@id, 'w')]"_s);
        QCOMPARE(buildXPath({}), QString());
    }

    // ---- python text semantics
    void stripUsesPythonWhitespace()
    {
        QCOMPARE(py::strip(u"\x1c a 　 "_s), u"a"_s);
        QCOMPARE(py::strip(u"​ a"_s), u"​ a"_s); // zero-width space is not whitespace
    }
    void casefoldIsFull()
    {
        QCOMPARE(py::casefold(u"Straße"_s), u"strasse"_s);
        QCOMPARE(py::casefold(u"ABC"_s), u"abc"_s);
    }
    void pathStemAndSuffix()
    {
        QCOMPARE(py::pathStem(u"a.b.xml"_s), u"a.b"_s);
        QCOMPARE(py::pathSuffix(u"a.b.XML"_s), u".XML"_s);
        QCOMPARE(py::pathSuffix(u".xml"_s), QString());
        QCOMPARE(py::pathSuffix(u"a."_s), QString());
        QCOMPARE(py::pathStem(u".hidden.xml"_s), u".hidden"_s);
    }
    void floatReprMatchesPython()
    {
        QCOMPARE(py::floatRepr(3.0), u"3.0"_s);
        QCOMPARE(py::floatRepr(0.1), u"0.1"_s);
        QCOMPARE(py::floatRepr(2.5), u"2.5"_s);
        QCOMPARE(py::floatRepr(-0.0), u"-0.0"_s);
        QCOMPARE(py::floatRepr(1e16), u"1e+16"_s);
        QCOMPARE(py::floatRepr(1.5e-5), u"1.5e-05"_s);
        QCOMPARE(py::floatRepr(std::numeric_limits<double>::quiet_NaN()), u"nan"_s);
    }
    void compareCodePoints()
    {
        QVERIFY(py::compareCodePoints(u"￿"_s, QString::fromUcs4(U"\U0001F600")) < 0);
        QVERIFY(py::compareCodePoints(u"a"_s, u"b"_s) < 0);
        QCOMPARE(py::compareCodePoints(u"x"_s, u"x"_s), 0);
    }
};

QTEST_GUILESS_MAIN(TestDomain)
#include "tst_domain.moc"
