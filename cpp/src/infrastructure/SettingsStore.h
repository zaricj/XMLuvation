#pragma once
// User preferences persisted with QSettings (port of infrastructure/settings_store.py).
//
// Same organisation, application and keys as the Python application, so both share the
// user's preferences. New in the C++ port: the export CSV delimiter and BOM.

#include <QByteArray>
#include <QSettings>
#include <QString>
#include <QStringList>

#include <memory>

namespace xmluvation {

inline const QString kDefaultTheme = QStringLiteral("dark_theme_default");
inline constexpr int kDefaultPreviewLimitMb = 20;
inline constexpr int kMaxRecentExpressions = 10;
inline constexpr int kMaxRecentFiles = 10;

class SettingsStore {
public:
    /// QSettings("Jovan", "XMLuvation").
    SettingsStore();
    /// For tests: use the given settings object (not owned).
    explicit SettingsStore(QSettings *settings);
    ~SettingsStore();

    QString theme() const;
    void setTheme(const QString &key);

    bool groupMatches() const;
    void setGroupMatches(bool value);

    bool promptOnExit() const;
    void setPromptOnExit(bool value);

    QStringList recentXPathExpressions() const;
    void setRecentXPathExpressions(const QStringList &values);

    QStringList recentTableFiles() const;
    void setRecentTableFiles(const QStringList &values);

    int xmlPreviewLimitMb() const;
    void setXmlPreviewLimitMb(int value);

    /// Export CSV delimiter: one of ",", ";", "\t", "|" (default ",").
    QChar exportCsvDelimiter() const;
    void setExportCsvDelimiter(QChar delimiter);

    /// Write a UTF-8 BOM at the start of the export CSV (default false).
    bool exportCsvBom() const;
    void setExportCsvBom(bool value);

    QByteArray windowGeometry() const;
    QByteArray windowState() const;
    void setWindowState(const QByteArray &geometry, const QByteArray &state);

    void sync();

private:
    std::unique_ptr<QSettings> m_owned;
    QSettings *m_s;
};

} // namespace xmluvation
