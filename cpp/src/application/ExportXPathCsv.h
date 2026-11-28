#pragma once
// Use case: evaluate XPath expressions over a folder of XML files and write one CSV file
// (port of application/export_xpath_csv.py).

#include "application/Cancellation.h"
#include "domain/Models.h"

#include <QString>
#include <QStringList>

#include <functional>

namespace xmluvation {

inline constexpr int kMaxWorkers = 32;

/// Upper bound on the summed size of XML files being parsed or waiting to be written.
///
/// XPath evaluation needs each file's full tree, which takes several times the file size
/// in RAM. Many small files still run `2 x workers` at a time; a multi-gigabyte file is
/// admitted alone, so peak memory follows the largest file, not the worker count.
inline constexpr qint64 kInflightBytesBudget = 256LL * 1024 * 1024;

int defaultWorkerCount();

/// Validate raw UI input and build an ExportSpec. Throws a validation AppError.
ExportSpec makeSpec(const QString &folder, const QStringList &xpaths, const QString &headersText,
                    const QString &output, bool groupMatches, int maxWorkers = 0,
                    CsvOptions csv = {});

/// Knobs for tests (the Python tests monkeypatch the same values).
struct ExportTuning {
    qint64 inflightBytesBudget = kInflightBytesBudget;
    /// Called on a worker thread when a file job starts (true) and ends (false).
    std::function<void(bool)> jobObserver;
};

/// Run the export. Rows are written in file-name order.
///
/// Files are processed in parallel with a bounded number of files in flight, and results
/// are written by the calling thread only. Per-file problems are collected in
/// ExportResult::errors; a failing output file throws OutputFileError. On cancellation
/// the CSV contains the rows written so far and `cancelled` is set.
ExportResult runExport(const ExportSpec &spec, ProgressReporter &reporter,
                       const CancellationToken &token, const ExportTuning &tuning = {});

/// User-facing completion message (same wording as the Python application).
QString summaryText(const ExportResult &result, int maxErrors = 20);

} // namespace xmluvation
