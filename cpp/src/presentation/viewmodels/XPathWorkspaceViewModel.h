#pragma once
// The list of XPath expressions, their CSV headers and the recent-expressions history
// (port of viewmodels/xpath_workspace_vm.py).

#include "domain/Models.h"
#include "infrastructure/SettingsStore.h"
#include "presentation/viewmodels/ViewModel.h"

#include <QStringList>

#include <optional>

namespace xmluvation {

class XPathWorkspaceViewModel : public ViewModel {
    Q_OBJECT
public:
    explicit XPathWorkspaceViewModel(SettingsStore &settings, QObject *parent = nullptr);

    QStringList expressions() const { return m_expressions; }
    QString headersText() const { return m_headersText; }
    QStringList recent() const { return m_recent; }

    /// Called by the view when the user edits the header field (no echo signal).
    void setHeadersText(const QString &text) { m_headersText = text; }

    QString buildExpression(const BuildCriteria &criteria);
    /// Validate and add one or more comma-separated expressions; all or nothing.
    bool addExpressions(const QString &text, const std::optional<BuildCriteria> &criteria = std::nullopt);
    void removeAt(int row);
    void removeAll();
    void applyPreset(const XPathPreset &preset);
    void useRecent(const QString &expression);
    void clearRecent();

Q_SIGNALS:
    void expressionsChanged(const QStringList &expressions);
    void headersTextChanged(const QString &text);
    void expressionInputChanged(const QString &text);
    void recentChanged(const QStringList &recent);

private:
    void setExpressions(const QStringList &expressions);
    void setHeaders(const QString &text);
    void addRecent(const QString &expression);

    SettingsStore &m_settings;
    QStringList m_expressions;
    QString m_headersText;
    QStringList m_recent;
};

} // namespace xmluvation
