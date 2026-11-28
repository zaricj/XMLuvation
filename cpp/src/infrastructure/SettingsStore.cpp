#include "infrastructure/SettingsStore.h"

#include <QVariant>

#include <algorithm>

namespace xmluvation {

namespace {

const QString kTheme = QStringLiteral("app_theme");
const QString kGroupMatches = QStringLiteral("group_matches");
const QString kPromptOnExit = QStringLiteral("prompt_on_exit");
const QString kRecentXPaths = QStringLiteral("recent_xpath_expressions");
const QString kRecentTables = QStringLiteral("recent_table_files");
const QString kPreviewLimit = QStringLiteral("xml_preview_limit_mb");
const QString kExportDelimiter = QStringLiteral("export_csv_delimiter");
const QString kExportBom = QStringLiteral("export_csv_bom");
const QString kGeometry = QStringLiteral("geometry");
const QString kWindowState = QStringLiteral("windowState");

const QString kDelimiters = QStringLiteral(",;\t|");

/// PySide writes Python lists as QStringList or QVariantList; a single string is stored
/// as a plain string by some QSettings back ends. Accept all three.
QStringList stringList(const QVariant &value)
{
    if (!value.isValid() || value.isNull())
        return {};
    if (value.metaType().id() == QMetaType::QString) {
        const QString s = value.toString();
        return s.isEmpty() ? QStringList{} : QStringList{s};
    }
    return value.toStringList();
}

bool toBool(const QVariant &value, bool fallback)
{
    if (!value.isValid())
        return fallback;
    if (value.metaType().id() == QMetaType::QString) {
        const QString s = value.toString().trimmed().toLower();
        if (s == u"true" || s == u"1")
            return true;
        if (s == u"false" || s == u"0" || s.isEmpty())
            return false;
        return fallback;
    }
    return value.toBool();
}

} // namespace

SettingsStore::SettingsStore()
    : m_owned(std::make_unique<QSettings>(QStringLiteral("Jovan"), QStringLiteral("XMLuvation"))),
      m_s(m_owned.get())
{
}

SettingsStore::SettingsStore(QSettings *settings) : m_s(settings) {}

SettingsStore::~SettingsStore() = default;

QString SettingsStore::theme() const
{
    return m_s->value(kTheme, kDefaultTheme).toString();
}

void SettingsStore::setTheme(const QString &key)
{
    m_s->setValue(kTheme, key);
}

bool SettingsStore::groupMatches() const
{
    return toBool(m_s->value(kGroupMatches), false);
}

void SettingsStore::setGroupMatches(bool value)
{
    m_s->setValue(kGroupMatches, value);
}

bool SettingsStore::promptOnExit() const
{
    return toBool(m_s->value(kPromptOnExit), true);
}

void SettingsStore::setPromptOnExit(bool value)
{
    m_s->setValue(kPromptOnExit, value);
}

QStringList SettingsStore::recentXPathExpressions() const
{
    return stringList(m_s->value(kRecentXPaths));
}

void SettingsStore::setRecentXPathExpressions(const QStringList &values)
{
    m_s->setValue(kRecentXPaths, values.mid(0, kMaxRecentExpressions));
}

QStringList SettingsStore::recentTableFiles() const
{
    return stringList(m_s->value(kRecentTables));
}

void SettingsStore::setRecentTableFiles(const QStringList &values)
{
    m_s->setValue(kRecentTables, values.mid(0, kMaxRecentFiles));
}

int SettingsStore::xmlPreviewLimitMb() const
{
    bool ok = false;
    const int value = m_s->value(kPreviewLimit, kDefaultPreviewLimitMb).toInt(&ok);
    return std::max(1, ok ? value : kDefaultPreviewLimitMb);
}

void SettingsStore::setXmlPreviewLimitMb(int value)
{
    m_s->setValue(kPreviewLimit, std::max(1, value));
}

QChar SettingsStore::exportCsvDelimiter() const
{
    const QString value = m_s->value(kExportDelimiter, QStringLiteral(",")).toString();
    if (value.size() == 1 && kDelimiters.contains(value.front()))
        return value.front();
    return u',';
}

void SettingsStore::setExportCsvDelimiter(QChar delimiter)
{
    m_s->setValue(kExportDelimiter, kDelimiters.contains(delimiter) ? QString(delimiter) : QStringLiteral(","));
}

bool SettingsStore::exportCsvBom() const
{
    return toBool(m_s->value(kExportBom), false);
}

void SettingsStore::setExportCsvBom(bool value)
{
    m_s->setValue(kExportBom, value);
}

QByteArray SettingsStore::windowGeometry() const
{
    return m_s->value(kGeometry).toByteArray();
}

QByteArray SettingsStore::windowState() const
{
    return m_s->value(kWindowState).toByteArray();
}

void SettingsStore::setWindowState(const QByteArray &geometry, const QByteArray &state)
{
    m_s->setValue(kGeometry, geometry);
    m_s->setValue(kWindowState, state);
}

void SettingsStore::sync()
{
    m_s->sync();
}

} // namespace xmluvation
