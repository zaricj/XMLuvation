#include "presentation/viewmodels/SettingsViewModel.h"

#include "presentation/Themes.h"

#include <algorithm>

namespace xmluvation {

SettingsViewModel::SettingsViewModel(SettingsStore &store, QObject *parent)
    : ViewModel(parent), m_store(store)
{
}

QString SettingsViewModel::theme() const
{
    const QString key = m_store.theme();
    return themes::contains(key) ? key : kDefaultTheme;
}

void SettingsViewModel::setTheme(const QString &key)
{
    if (!themes::contains(key)) {
        warning(QStringLiteral("Theme Error"), QStringLiteral("Unknown theme: %1").arg(key));
        return;
    }
    m_store.setTheme(key);
    Q_EMIT themeChanged(key);
}

void SettingsViewModel::setPreviewLimitMb(int value)
{
    value = std::clamp(value, 1, kMaxPreviewLimitMb);
    m_store.setXmlPreviewLimitMb(value);
    Q_EMIT previewLimitChanged(value);
    Q_EMIT logAppended(QStringLiteral("XML preview limit set to %1 MB.").arg(value));
}

void SettingsViewModel::saveWindowState(const QByteArray &geometry, const QByteArray &state)
{
    m_store.setWindowState(geometry, state);
    m_store.sync();
}

} // namespace xmluvation
