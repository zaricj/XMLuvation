#pragma once
// Running the XPath search + CSV export, and the folder's XML file count
// (port of viewmodels/export_vm.py).

#include "domain/Models.h"
#include "presentation/TaskRunner.h"
#include "presentation/viewmodels/ViewModel.h"

#include <QStringList>
#include <QTimer>

namespace xmluvation {

inline constexpr int kFolderCountDebounceMs = 300;

class ExportViewModel : public ViewModel {
    Q_OBJECT
public:
    explicit ExportViewModel(TaskRunner &runner, QObject *parent = nullptr);

    bool running() const { return m_handle.isValid(); }

    void start(const QString &folder, const QString &output, const QString &headersText,
               const QStringList &expressions, bool groupMatches, CsvOptions csv);
    void cancel();

    /// Debounced, off the GUI thread.
    void folderChanged(const QString &folder);

Q_SIGNALS:
    void runningChanged(bool running);
    void progressChanged(int percent);
    void statusChanged(const QString &text); ///< "Processed i/n"
    void folderCountChanged(const QString &text);
    /// The export finished (also when cancelled) and wrote `path`.
    void exportFinished(const QString &path);

private:
    void countNow();

    TaskRunner &m_runner;
    TaskHandle m_handle;
    QTimer m_countTimer;
    QString m_countFolder;
    int m_countGeneration = 0;
};

} // namespace xmluvation
