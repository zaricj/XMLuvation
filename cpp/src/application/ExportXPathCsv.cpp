#include "application/ExportXPathCsv.h"

#include "domain/Errors.h"
#include "domain/PyText.h"
#include "domain/Rows.h"
#include "domain/XPathText.h"
#include "infrastructure/CsvWriter.h"
#include "infrastructure/XmlEngine.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFuture>
#include <QLoggingCategory>
#include <QThread>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <deque>

Q_LOGGING_CATEGORY(lcExport, "xmluvation.export")

namespace xmluvation {

int defaultWorkerCount()
{
    const int cores = QThread::idealThreadCount();
    return std::min(cores > 0 ? cores : 4, kMaxWorkers);
}

ExportSpec makeSpec(const QString &folder, const QStringList &xpaths, const QString &headersText,
                    const QString &output, bool groupMatches, int maxWorkers, CsvOptions csv)
{
    const QString folderText = py::strip(folder);
    if (folderText.isEmpty() || !QFileInfo(folderText).isDir())
        throw ValidationError(QStringLiteral("Please select a valid XML folder directory."),
                              QStringLiteral("Invalid XML Folder"));
    const QString outputText = py::strip(output);
    if (outputText.isEmpty())
        throw ValidationError(QStringLiteral("Please select a CSV output directory."),
                              QStringLiteral("Invalid CSV Output"));
    if (py::pathSuffix(QFileInfo(outputText).fileName()).toLower() != QStringLiteral(".csv"))
        throw ValidationError(QStringLiteral("Please set a valid output file path ending in .csv."),
                              QStringLiteral("CSV Output Path is Invalid"));
    if (xpaths.isEmpty())
        throw ValidationError(QStringLiteral("Please add at least one XPath expression."),
                              QStringLiteral("No XPath Expressions"));
    const QStringList headers = parseHeaders(headersText);
    if (headers.isEmpty())
        throw ValidationError(
            QStringLiteral("No headers or XPath expressions found. Please add expressions and headers."),
            QStringLiteral("Empty Configuration"));
    if (headers.size() != xpaths.size())
        throw ValidationError(
            QStringLiteral("CSV headers length (%1) doesn't match XPath expressions length (%2)")
                .arg(headers.size())
                .arg(xpaths.size()),
            QStringLiteral("Header/XPath Length Mismatch"));
    const QStringList duplicates = duplicateHeaders(headers);
    if (!duplicates.isEmpty())
        throw ValidationError(
            QStringLiteral("Each CSV header must be unique, otherwise columns overwrite each other.\n"
                           "Duplicate: %1")
                .arg(duplicates.join(QStringLiteral(", "))),
            QStringLiteral("Duplicate CSV Headers"));
    for (const QString &xpath : xpaths)
        validateXPath(xpath);

    ExportSpec spec;
    spec.folder = folderText;
    spec.xpaths = xpaths;
    spec.headers = headers;
    spec.output = outputText;
    spec.groupMatches = groupMatches;
    spec.maxWorkers = std::clamp(maxWorkers > 0 ? maxWorkers : defaultWorkerCount(), 1, kMaxWorkers);
    spec.csv = csv;
    return spec;
}

namespace {

struct Pending {
    XmlFileEntry file;
    QFuture<FileOutcome> future;
};

void collect(const XmlFileEntry &file, FileOutcome outcome, CsvWriter &writer, ExportResult &result)
{
    result.processedFiles += 1;
    switch (outcome.status) {
    case FileOutcome::Status::ParseError:
        qCWarning(lcExport).noquote() << "Skipped unparsable file" << file.path << ":" << outcome.failure;
        result.errors.append({file.fileName, outcome.failure});
        return;
    case FileOutcome::Status::Failed:
        result.errors.append({file.fileName, outcome.failure});
        return;
    case FileOutcome::Status::Skipped:
    case FileOutcome::Status::Ok:
        break;
    }
    for (const QString &message : std::as_const(outcome.errors)) {
        qCWarning(lcExport).noquote() << file.fileName + QStringLiteral(": ") + message;
        result.errors.append({file.fileName, message});
    }
    if (!outcome.rows.isEmpty()) {
        for (const Row &row : std::as_const(outcome.rows))
            writer.writeRow(row);
        result.rowsWritten += outcome.rows.size();
        result.filesWithMatches += 1;
    }
    result.totalMatches += outcome.totalMatches;
}

} // namespace

ExportResult runExport(const ExportSpec &spec, ProgressReporter &reporter,
                       const CancellationToken &token, const ExportTuning &tuning)
{
    initXmlLibrary();
    QElapsedTimer timer;
    timer.start();

    ExportResult result;
    result.output = spec.output;
    const QList<XmlFileEntry> files = listXmlFiles(spec.folder);
    result.totalFiles = files.size();
    if (files.isEmpty())
        throw ValidationError(QStringLiteral("No XML files found in selected folder."),
                              QStringLiteral("No XML Files Found"));

    QList<bool> valueFlags;
    for (const QString &xpath : spec.xpaths)
        valueFlags.append(isValueXPath(xpath));
    const QStringList columns = csvColumns(spec.headers, valueFlags);
    reporter.message(QStringLiteral("Starting search and CSV export of %1 files with %2 threads...")
                         .arg(files.size())
                         .arg(spec.maxWorkers));

    CsvDialect dialect;
    dialect.delimiter = spec.csv.delimiter;
    dialect.bom = spec.csv.bom;
    CsvWriter writer(spec.output, dialect);
    writer.writeRow(columns);

    // Jobs stop when the user cancels or when this function leaves early (write error).
    const CancellationToken jobs = CancellationToken::childOf(token);
    QThreadPool pool;
    pool.setMaxThreadCount(spec.maxWorkers);
    pool.setObjectName(QStringLiteral("XMLProcessor"));
    struct PoolGuard {
        QThreadPool &pool;
        const CancellationToken &jobs;
        ~PoolGuard()
        {
            jobs.cancel(); // queued jobs return at once, running parses abort
            pool.waitForDone();
        }
    } guard{pool, jobs};

    const QStringList xpaths = spec.xpaths;
    const QStringList headers = spec.headers;
    const bool group = spec.groupMatches;
    const auto observer = tuning.jobObserver;
    auto submit = [&](const XmlFileEntry &file) {
        return QtConcurrent::run(&pool, [file, xpaths, headers, group, columns, jobs, observer] {
            if (observer)
                observer(true);
            FileOutcome outcome = evaluateFile(file, xpaths, headers, group, columns, jobs);
            if (observer)
                observer(false);
            return outcome;
        });
    };

    const qsizetype window = qsizetype(spec.maxWorkers) * 2;
    std::deque<Pending> pending;
    qint64 inflightBytes = 0;
    qsizetype nextIndex = 0;
    while (!pending.empty() || nextIndex < files.size()) {
        while (!token.cancelled() && nextIndex < files.size() && qsizetype(pending.size()) < window) {
            const XmlFileEntry &file = files[nextIndex];
            if (!pending.empty() && inflightBytes + file.size > tuning.inflightBytesBudget)
                break; // wait for earlier files to free their trees
            pending.push_back({file, submit(file)});
            inflightBytes += file.size;
            ++nextIndex;
        }
        if (token.cancelled()) {
            result.cancelled = true;
            break;
        }
        Pending front = std::move(pending.front());
        pending.pop_front();
        front.future.waitForFinished();
        FileOutcome outcome = front.future.takeResult();
        if (outcome.status == FileOutcome::Status::Skipped && token.cancelled()) {
            result.cancelled = true; // cancelled while this file was being parsed
            break;
        }
        collect(front.file, std::move(outcome), writer, result);
        inflightBytes -= front.file.size;
        reporter.progress(result.processedFiles, result.totalFiles,
                          QStringLiteral("Processed %1/%2").arg(result.processedFiles).arg(result.totalFiles));
    }
    pending.clear();
    writer.close();
    result.elapsedSeconds = double(timer.nsecsElapsed()) / 1e9;
    return result;
}

QString summaryText(const ExportResult &result, int maxErrors)
{
    QStringList lines{
        result.cancelled ? QStringLiteral("CSV export aborted by user.")
                         : QStringLiteral("CSV export completed successfully!"),
        QStringLiteral("Files processed: %1/%2").arg(result.processedFiles).arg(result.totalFiles),
        QStringLiteral("Files with matches: %1").arg(result.filesWithMatches),
        QStringLiteral("Total matches found: %1").arg(result.totalMatches),
        QStringLiteral("Rows written to CSV: %1").arg(result.rowsWritten),
        QStringLiteral("Output saved: %1").arg(QDir::toNativeSeparators(result.output)),
        QStringLiteral("Elapsed time: %1 seconds").arg(result.elapsedSeconds, 0, 'f', 2),
    };
    if (!result.errors.isEmpty()) {
        lines.append(QStringLiteral("Errors encountered: %1").arg(result.errors.size()));
        const qsizetype shown = std::min<qsizetype>(result.errors.size(), maxErrors);
        for (qsizetype i = 0; i < shown; ++i)
            lines.append(QStringLiteral("  %1: %2").arg(result.errors[i].fileName, result.errors[i].message));
        if (result.errors.size() > maxErrors)
            lines.append(QStringLiteral("  ... and %1 more (see log file)").arg(result.errors.size() - maxErrors));
    }
    return lines.join(u'\n');
}

} // namespace xmluvation
