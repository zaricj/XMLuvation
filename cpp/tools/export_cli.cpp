// Command-line front end of the export engine, for differential testing against the
// Python implementation and for scripted exports.
//
//   xmluvation_export_cli <spec.json>
//
// spec.json: {"folder": "...", "output": "...csv", "xpaths": [...], "headers": [...],
//             "group": false, "workers": 4, "delimiter": ",", "bom": false}
// Prints the summary text; exit code 0 on success, 2 on an error.

#include "application/ExportXPathCsv.h"
#include "domain/Errors.h"
#include "infrastructure/XmlEngine.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

#include <cstdio>

using namespace xmluvation;

namespace {

QStringList strings(const QJsonValue &value)
{
    QStringList out;
    for (const QJsonValue &v : value.toArray())
        out.append(v.toString());
    return out;
}

void print(FILE *stream, const QString &text)
{
    std::fputs(text.toUtf8().constData(), stream);
    std::fputs("\n", stream);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = QCoreApplication::arguments();
    if (args.size() != 2) {
        print(stderr, QStringLiteral("usage: xmluvation_export_cli <spec.json>"));
        return 2;
    }
    QFile file(args[1]);
    if (!file.open(QIODevice::ReadOnly)) {
        print(stderr, QStringLiteral("cannot read %1").arg(args[1]));
        return 2;
    }
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    initXmlLibrary();
    try {
        CsvOptions csv;
        const QString delimiter = json.value(QStringLiteral("delimiter")).toString(QStringLiteral(","));
        csv.delimiter = delimiter.isEmpty() ? QChar(u',') : delimiter.front();
        csv.bom = json.value(QStringLiteral("bom")).toBool(false);
        const ExportSpec spec = makeSpec(json.value(QStringLiteral("folder")).toString(),
                                         strings(json.value(QStringLiteral("xpaths"))),
                                         strings(json.value(QStringLiteral("headers"))).join(QStringLiteral(", ")),
                                         json.value(QStringLiteral("output")).toString(),
                                         json.value(QStringLiteral("group")).toBool(false),
                                         json.value(QStringLiteral("workers")).toInt(0), csv);
        NullReporter reporter;
        const ExportResult result = runExport(spec, reporter, CancellationToken());
        print(stdout, summaryText(result, 1000));
        return 0;
    } catch (const AppError &e) {
        print(stderr, e.title() + QStringLiteral(": ") + e.message());
        return 2;
    }
}
