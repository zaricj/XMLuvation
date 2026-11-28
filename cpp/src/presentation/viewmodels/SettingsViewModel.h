#pragma once
// User preferences: theme, exit prompt, grouping, preview limit, export CSV format
// (port of viewmodels/settings_vm.py).

#include "infrastructure/SettingsStore.h"
#include "presentation/viewmodels/ViewModel.h"

#include <QByteArray>

namespace xmluvation {

inline constexpr int kMaxPreviewLimitMb = 2048;

class SettingsViewModel : public ViewModel {
    Q_OBJECT
public:
    explicit SettingsViewModel(SettingsStore &store, QObject *parent = nullptr);

    QString theme() const;
    void setTheme(const QString &key);

    bool promptOnExit() const { return m_store.promptOnExit(); }
    void setPromptOnExit(bool value) { m_store.setPromptOnExit(value); }

    bool groupMatches() const { return m_store.groupMatches(); }
    void setGroupMatches(bool value) { m_store.setGroupMatches(value); }

    int previewLimitMb() const { return m_store.xmlPreviewLimitMb(); }
    void setPreviewLimitMb(int value);

    QChar exportCsvDelimiter() const { return m_store.exportCsvDelimiter(); }
    void setExportCsvDelimiter(QChar delimiter) { m_store.setExportCsvDelimiter(delimiter); }
    bool exportCsvBom() const { return m_store.exportCsvBom(); }
    void setExportCsvBom(bool value) { m_store.setExportCsvBom(value); }

    QByteArray windowGeometry() const { return m_store.windowGeometry(); }
    QByteArray windowState() const { return m_store.windowState(); }
    void saveWindowState(const QByteArray &geometry, const QByteArray &state);

Q_SIGNALS:
    void themeChanged(const QString &key);
    void previewLimitChanged(int megabytes);

private:
    SettingsStore &m_store;
};

} // namespace xmluvation
