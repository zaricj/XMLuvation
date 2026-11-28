#include "presentation/viewmodels/ExportViewModel.h"

#include "application/ExportXPathCsv.h"
#include "domain/Errors.h"
#include "infrastructure/XmlEngine.h"

#include <QDir>
#include <QFileInfo>

namespace xmluvation {

ExportViewModel::ExportViewModel(TaskRunner &runner, QObject *parent)
    : ViewModel(parent), m_runner(runner)
{
    m_countTimer.setSingleShot(true);
    m_countTimer.setInterval(kFolderCountDebounceMs);
    connect(&m_countTimer, &QTimer::timeout, this, &ExportViewModel::countNow);
}

void ExportViewModel::start(const QString &folder, const QString &output, const QString &headersText,
                            const QStringList &expressions, bool groupMatches, CsvOptions csv)
{
    if (m_handle.isValid())
        return;
    ExportSpec spec;
    try {
        spec = makeSpec(folder, expressions, headersText, output, groupMatches, 0, csv);
    } catch (...) {
        reportError(std::current_exception());
        return;
    }
    Q_EMIT progressChanged(0);
    Q_EMIT statusChanged(QString());
    Q_EMIT runningChanged(true);
    m_handle = m_runner.start<ExportResult>(
        [spec](TaskContext &ctx) { return runExport(spec, ctx, ctx.token()); },
        [this](const ExportResult &result) {
            Q_EMIT logReplaced(summaryText(result));
            Q_EMIT exportFinished(result.output);
        },
        TaskCallbacks{
            .onError = [this](std::exception_ptr e) { reportError(e, QStringLiteral("CSV Export Error")); },
            .onProgress =
                [this](qint64 done, qint64 total, const QString &text) {
                    Q_EMIT progressChanged(total ? int(done * 100 / total) : 0);
                    Q_EMIT statusChanged(text);
                },
            .onMessage = [this](const QString &text) { Q_EMIT logAppended(text); },
            .onCancelled = {},
            .onFinished =
                [this] {
                    m_handle = {};
                    Q_EMIT runningChanged(false);
                },
        });
}

void ExportViewModel::cancel()
{
    if (m_handle.isValid()) {
        Q_EMIT logAppended(QStringLiteral("Aborting CSV export..."));
        m_handle.cancel();
    }
}

void ExportViewModel::folderChanged(const QString &folder)
{
    m_countFolder = folder;
    m_countTimer.start();
}

void ExportViewModel::countNow()
{
    const int generation = ++m_countGeneration;
    const QString folder = m_countFolder.trimmed();
    if (folder.isEmpty()) {
        Q_EMIT folderCountChanged(QString());
        return;
    }
    m_runner.start<qint64>(
        [folder](TaskContext &) -> qint64 {
            if (!QFileInfo(folder).isDir())
                throw AppError(QStringLiteral("The system cannot find the path specified: '%1'")
                                   .arg(QDir::toNativeSeparators(folder)));
            return countXmlFiles(folder);
        },
        [this, generation](const qint64 &count) {
            if (generation != m_countGeneration)
                return; // a newer request is pending
            Q_EMIT folderCountChanged(count ? QStringLiteral("Found %1 XML Files").arg(count)
                                            : QStringLiteral("No XML files found"));
        },
        TaskCallbacks{.onError = [this, generation](std::exception_ptr e) {
            if (generation != m_countGeneration)
                return;
            QString message;
            try {
                std::rethrow_exception(e);
            } catch (const std::exception &ex) {
                message = QString::fromUtf8(ex.what());
            } catch (...) {
                message = QStringLiteral("unknown error");
            }
            Q_EMIT folderCountChanged(QStringLiteral("Error counting XML files: %1").arg(message));
        }});
}

} // namespace xmluvation
