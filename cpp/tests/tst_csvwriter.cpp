// CSV quoting must match Python's csv module (QUOTE_MINIMAL, CRLF) byte for byte.

#include "domain/Errors.h"
#include "infrastructure/CsvWriter.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace xmluvation;
using namespace Qt::StringLiterals;

namespace {
QByteArray record(const QStringList &fields, QChar delimiter = u',')
{
    QByteArray out;
    CsvDialect dialect;
    dialect.delimiter = delimiter;
    appendCsvRecord(out, fields, dialect);
    return out;
}
} // namespace

class TestCsvWriter : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void plainFields() { QCOMPARE(record({u"a"_s, u"b"_s, QString()}), QByteArray("a,b,\r\n")); }
    void quotesWhenNeeded()
    {
        QCOMPARE(record({u"a,b"_s}), QByteArray("\"a,b\"\r\n"));
        QCOMPARE(record({u"say \"hi\""_s}), QByteArray("\"say \"\"hi\"\"\"\r\n"));
        QCOMPARE(record({u"line\nbreak"_s, u"cr\rx"_s}), QByteArray("\"line\nbreak\",\"cr\rx\"\r\n"));
        // Leading/trailing spaces and semicolons are not special with a comma delimiter.
        QCOMPARE(record({u" x "_s, u"a;b"_s}), QByteArray(" x ,a;b\r\n"));
    }
    void delimiterSpecificQuoting()
    {
        QCOMPARE(record({u"a;b"_s, u"c,d"_s}, u';'), QByteArray("\"a;b\";c,d\r\n"));
        QCOMPARE(record({u"a\tb"_s, u"c"_s}, u'\t'), QByteArray("\"a\tb\"\tc\r\n"));
        QCOMPARE(record({u"a|b"_s, u"c"_s}, u'|'), QByteArray("\"a|b\"|c\r\n"));
    }
    void singleEmptyFieldIsQuoted() { QCOMPARE(record({QString()}), QByteArray("\"\"\r\n")); }
    void utf8Encoding() { QCOMPARE(record({u"Prüfung & Test"_s}), QByteArray("Pr\xc3\xbc" "fung & Test\r\n")); }

    void writesBomOnlyWhenAsked()
    {
        QTemporaryDir dir;
        const QString withBom = dir.filePath(u"bom.csv"_s);
        const QString without = dir.filePath(u"plain.csv"_s);
        {
            CsvWriter writer(withBom, CsvDialect{u',', CsvDialect::Encoding::Utf8, true});
            writer.writeRow({u"ä"_s});
            writer.close();
        }
        {
            CsvWriter writer(without, CsvDialect{});
            writer.writeRow({u"ä"_s});
            writer.close();
        }
        QFile a(withBom), b(without);
        QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
        QCOMPARE(a.readAll(), QByteArray("\xEF\xBB\xBF\xC3\xA4\r\n"));
        QCOMPARE(b.readAll(), QByteArray("\xC3\xA4\r\n"));
    }

    void streamsLargeOutput()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"big.csv"_s);
        {
            CsvWriter writer(path, CsvDialect{});
            for (int i = 0; i < 200000; ++i)
                writer.writeRow({QString::number(i), u"value, with comma"_s});
            writer.close();
        }
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray all = file.readAll();
        QCOMPARE(all.count("\r\n"), 200000);
        QVERIFY(all.endsWith("199999,\"value, with comma\"\r\n"));
    }

    void unwritablePathThrowsOutputFileError()
    {
        QTemporaryDir dir;
        // A directory with the target's name cannot be opened as a file.
        const QString path = dir.filePath(u"out.csv"_s);
        QVERIFY(QDir().mkpath(path));
        try {
            CsvWriter writer(path, CsvDialect{});
            QFAIL("expected OutputFileError");
        } catch (const AppError &e) {
            QCOMPARE(e.kind(), AppError::Kind::OutputFile);
        }
    }
};

QTEST_GUILESS_MAIN(TestCsvWriter)
#include "tst_csvwriter.moc"
